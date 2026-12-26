#include <Arduino.h>
#include <math.h>

#include "esp_heap_caps.h"
#include "esp_timer.h"
#include "img_converters.h"

#include <Chirale_TensorFlowLite.h>
#include "tensorflow/lite/micro/all_ops_resolver.h"
#include "tensorflow/lite/micro/micro_interpreter.h"
#include "tensorflow/lite/schema/schema_generated.h"

#include "compact_b_int8_model.h"

#include "camera.h"
#include "tinyml.h"


// ======================================================
// MODEL SETTINGS
// ======================================================

static constexpr int MODEL_WIDTH = 128;
static constexpr int MODEL_HEIGHT = 128;
static constexpr int MODEL_CHANNELS = 3;

static constexpr int CLASS_COUNT = 3;


// Порядок классов именно такой,
// как использовался при обучении модели.
static const char* CLASS_NAMES[CLASS_COUNT] =
{
    "cucumber",
    "other",
    "tomato"
};


// ======================================================
// TENSORFLOW LITE MICRO
// ======================================================

static constexpr size_t TENSOR_ARENA_SIZE =
    512 * 1024;


static uint8_t* tensorArena = nullptr;

static const tflite::Model* model = nullptr;

static tflite::MicroInterpreter* interpreter = nullptr;

static TfLiteTensor* inputTensor = nullptr;
static TfLiteTensor* outputTensor = nullptr;


// ======================================================
// JPEG -> RGB BUFFER
// ======================================================

// Полный JPEG 800x600 будет временно
// декодироваться сюда как RGB888.
//
// 800 * 600 * 3 = 1 440 000 байт.
//
// Буфер хранится в PSRAM и выделяется один раз.

static uint8_t* rgbBuffer = nullptr;

static size_t rgbBufferCapacity = 0;


// ======================================================
// RESULT
// ======================================================

static bool tinymlReady = false;

static int lastPredictionIndex = -1;

static float lastScores[CLASS_COUNT] =
{
    0.0f,
    0.0f,
    0.0f
};

static float lastInferenceTimeMs = 0.0f;


// ======================================================
// RGB BUFFER
// ======================================================

static bool ensureRgbBuffer(
    size_t requiredSize
)
{
    if (
        rgbBuffer != nullptr &&
        rgbBufferCapacity >= requiredSize
    )
    {
        return true;
    }


    uint8_t* newBuffer =
        (uint8_t*)heap_caps_malloc(
            requiredSize,
            MALLOC_CAP_SPIRAM |
            MALLOC_CAP_8BIT
        );


    if (newBuffer == nullptr)
    {
        Serial.printf(
            "TinyML: cannot allocate RGB buffer: %u bytes\n",
            (unsigned int)requiredSize
        );

        return false;
    }


    if (rgbBuffer != nullptr)
    {
        heap_caps_free(
            rgbBuffer
        );
    }


    rgbBuffer = newBuffer;

    rgbBufferCapacity =
        requiredSize;


    Serial.printf(
        "TinyML RGB buffer allocated: %u bytes\n",
        (unsigned int)rgbBufferCapacity
    );


    return true;
}


// ======================================================
// QUANTIZATION
// ======================================================

static int8_t quantizePixel(
    uint8_t pixel
)
{
    const float scale =
        inputTensor->params.scale;

    const int zeroPoint =
        inputTensor->params.zero_point;


    float quantized =
        ((float)pixel / scale) +
        zeroPoint;


    int value =
        (int)roundf(
            quantized
        );


    if (value < -128)
    {
        value = -128;
    }

    if (value > 127)
    {
        value = 127;
    }


    return (int8_t)value;
}


// ======================================================
// PREPROCESS RGB888 -> 128x128 INT8
// ======================================================
//
// Обучение:
//     image
//       ↓
//     central square crop
//       ↓
//     resize 128x128
//       ↓
//     RGB
//
// Для кадра 800x600:
//     центральный crop = 600x600
//     X: 100 ... 699
//     Y: 0 ... 599
//
// Используем bilinear resize.
// ======================================================

static bool preprocessFrame(
    const uint8_t* rgb,
    uint16_t sourceWidth,
    uint16_t sourceHeight
)
{
    if (
        rgb == nullptr ||
        inputTensor == nullptr
    )
    {
        return false;
    }


    const int cropSize =
        min(
            (int)sourceWidth,
            (int)sourceHeight
        );


    const int cropX =
        ((int)sourceWidth -
         cropSize) / 2;

    const int cropY =
        ((int)sourceHeight -
         cropSize) / 2;


    const float scaleX =
        (float)cropSize /
        (float)MODEL_WIDTH;

    const float scaleY =
        (float)cropSize /
        (float)MODEL_HEIGHT;


    int outputIndex = 0;


    for (
        int dstY = 0;
        dstY < MODEL_HEIGHT;
        dstY++
    )
    {
        float srcY =
            cropY +
            (dstY + 0.5f) *
                scaleY -
            0.5f;


        int y0 =
            (int)floorf(srcY);

        int y1 =
            y0 + 1;


        float fy =
            srcY - y0;


        if (y0 < cropY)
        {
            y0 = cropY;
            fy = 0.0f;
        }

        if (
            y1 >=
            cropY + cropSize
        )
        {
            y1 =
                cropY +
                cropSize -
                1;
        }


        for (
            int dstX = 0;
            dstX < MODEL_WIDTH;
            dstX++
        )
        {
            float srcX =
                cropX +
                (dstX + 0.5f) *
                    scaleX -
                0.5f;


            int x0 =
                (int)floorf(srcX);

            int x1 =
                x0 + 1;


            float fx =
                srcX - x0;


            if (x0 < cropX)
            {
                x0 = cropX;
                fx = 0.0f;
            }

            if (
                x1 >=
                cropX + cropSize
            )
            {
                x1 =
                    cropX +
                    cropSize -
                    1;
            }


            const uint8_t* p00 =
                rgb +
                (
                    y0 *
                    sourceWidth +
                    x0
                ) * 3;


            const uint8_t* p10 =
                rgb +
                (
                    y0 *
                    sourceWidth +
                    x1
                ) * 3;


            const uint8_t* p01 =
                rgb +
                (
                    y1 *
                    sourceWidth +
                    x0
                ) * 3;


            const uint8_t* p11 =
                rgb +
                (
                    y1 *
                    sourceWidth +
                    x1
                ) * 3;


            // RGB channels
            for (
                int c = 0;
                c < 3;
                c++
            )
            {
                float top =
                    p00[c] *
                        (1.0f - fx) +
                    p10[c] *
                        fx;


                float bottom =
                    p01[c] *
                        (1.0f - fx) +
                    p11[c] *
                        fx;


                float value =
                    top *
                        (1.0f - fy) +
                    bottom *
                        fy;


                uint8_t pixel =
                    (uint8_t)roundf(
                        value
                    );


                inputTensor
                    ->data
                    .int8[
                        outputIndex++
                    ] =
                        quantizePixel(
                            pixel
                        );
            }
        }
    }


    return true;
}


// ======================================================
// INITIALIZE TINYML
// ======================================================

bool initTinyML()
{
    Serial.println();
    Serial.println(
        "Initializing TinyML..."
    );


    // --------------------------------------------------
    // Load model
    // --------------------------------------------------

    model =
        tflite::GetModel(
            g_compact_b_model
        );


    if (model == nullptr)
    {
        Serial.println(
            "TinyML: model is null"
        );

        return false;
    }


    if (
        model->version() !=
        TFLITE_SCHEMA_VERSION
    )
    {
        Serial.printf(
            "TinyML schema mismatch: model=%d runtime=%d\n",
            model->version(),
            TFLITE_SCHEMA_VERSION
        );

        return false;
    }


    // --------------------------------------------------
    // Tensor arena in PSRAM
    // --------------------------------------------------

    tensorArena =
        (uint8_t*)heap_caps_malloc(
            TENSOR_ARENA_SIZE,
            MALLOC_CAP_SPIRAM |
            MALLOC_CAP_8BIT
        );


    if (tensorArena == nullptr)
    {
        Serial.println(
            "TinyML: tensor arena allocation failed"
        );

        return false;
    }


    Serial.printf(
        "TinyML tensor arena: %u bytes\n",
        (unsigned int)
            TENSOR_ARENA_SIZE
    );


    // --------------------------------------------------
    // Resolver
    // --------------------------------------------------

    static tflite::AllOpsResolver
        resolver;


    // --------------------------------------------------
    // Interpreter
    // --------------------------------------------------

    static tflite::MicroInterpreter
        staticInterpreter(
            model,
            resolver,
            tensorArena,
            TENSOR_ARENA_SIZE
        );


    interpreter =
        &staticInterpreter;


    // --------------------------------------------------
    // Allocate tensors
    // --------------------------------------------------

    if (
        interpreter
            ->AllocateTensors() !=
        kTfLiteOk
    )
    {
        Serial.println(
            "TinyML: AllocateTensors failed"
        );

        return false;
    }


    inputTensor =
        interpreter->input(0);

    outputTensor =
        interpreter->output(0);


    if (
        inputTensor == nullptr ||
        outputTensor == nullptr
    )
    {
        Serial.println(
            "TinyML: tensors not found"
        );

        return false;
    }


    // --------------------------------------------------
    // Verify INT8 input
    // --------------------------------------------------

    if (
        inputTensor->type !=
        kTfLiteInt8
    )
    {
        Serial.printf(
            "TinyML: unexpected input type: %d\n",
            inputTensor->type
        );

        return false;
    }


    if (
        outputTensor->type !=
        kTfLiteInt8
    )
    {
        Serial.printf(
            "TinyML: unexpected output type: %d\n",
            outputTensor->type
        );

        return false;
    }


    // --------------------------------------------------
    // Print tensor info
    // --------------------------------------------------

    Serial.printf(
        "Input scale: %.8f\n",
        inputTensor->params.scale
    );

    Serial.printf(
        "Input zero point: %d\n",
        inputTensor->params.zero_point
    );

    Serial.printf(
        "Output scale: %.8f\n",
        outputTensor->params.scale
    );

    Serial.printf(
        "Output zero point: %d\n",
        outputTensor->params.zero_point
    );


    Serial.printf(
        "Input bytes: %u\n",
        (unsigned int)
            inputTensor->bytes
    );


    Serial.printf(
        "Output bytes: %u\n",
        (unsigned int)
            outputTensor->bytes
    );


    // Our Compact B expects:
    // 128 x 128 x 3 = 49152 int8 values.

    if (
        inputTensor->bytes !=
        MODEL_WIDTH *
        MODEL_HEIGHT *
        MODEL_CHANNELS
    )
    {
        Serial.println(
            "TinyML: unexpected input size"
        );

        return false;
    }


    if (
        outputTensor->bytes !=
        CLASS_COUNT
    )
    {
        Serial.println(
            "TinyML: unexpected output size"
        );

        return false;
    }


    tinymlReady = true;


    Serial.println(
        "TinyML: OK"
    );


    return true;
}


// ======================================================
// RUN INFERENCE
// ======================================================

bool runTinyMLInference()
{
    if (!tinymlReady)
    {
        Serial.println(
            "TinyML not initialized"
        );

        return false;
    }


    if (!isFrameReady())
    {
        Serial.println(
            "TinyML: camera frame not ready"
        );

        return false;
    }


    // --------------------------------------------------
    // JPEG frame
    // --------------------------------------------------

    const uint8_t* jpeg =
        getLatestFrame();

    const size_t jpegSize =
        getLatestFrameSize();

    const uint16_t width =
        getLatestFrameWidth();

    const uint16_t height =
        getLatestFrameHeight();


    if (
        jpeg == nullptr ||
        jpegSize == 0 ||
        width == 0 ||
        height == 0
    )
    {
        Serial.println(
            "TinyML: invalid camera frame"
        );

        return false;
    }


    // --------------------------------------------------
    // Allocate RGB888 buffer
    // --------------------------------------------------

    const size_t rgbSize =
        (size_t)width *
        (size_t)height *
        3;


    if (
        !ensureRgbBuffer(
            rgbSize
        )
    )
    {
        return false;
    }


    // --------------------------------------------------
    // JPEG -> RGB888
    // --------------------------------------------------

    const int64_t decodeStart =
        esp_timer_get_time();


    bool decodeOk =
        fmt2rgb888(
            jpeg,
            jpegSize,
            PIXFORMAT_JPEG,
            rgbBuffer
        );


    const int64_t decodeEnd =
        esp_timer_get_time();


    if (!decodeOk)
    {
        Serial.println(
            "TinyML: JPEG decode failed"
        );

        return false;
    }


    // --------------------------------------------------
    // Central crop + resize + INT8
    // --------------------------------------------------

    const int64_t preprocessStart =
        esp_timer_get_time();


    if (
        !preprocessFrame(
            rgbBuffer,
            width,
            height
        )
    )
    {
        Serial.println(
            "TinyML: preprocessing failed"
        );

        return false;
    }


    const int64_t preprocessEnd =
        esp_timer_get_time();


    // --------------------------------------------------
    // Inference
    // --------------------------------------------------

    const int64_t inferenceStart =
        esp_timer_get_time();


    TfLiteStatus status =
        interpreter->Invoke();


    const int64_t inferenceEnd =
        esp_timer_get_time();


    if (status != kTfLiteOk)
    {
        Serial.println(
            "TinyML: Invoke failed"
        );

        return false;
    }


    lastInferenceTimeMs =
        (inferenceEnd -
         inferenceStart) /
        1000.0f;


    // --------------------------------------------------
    // Read INT8 outputs
    // --------------------------------------------------

    int bestIndex = 0;

    float bestScore =
        -1000.0f;


    for (
        int i = 0;
        i < CLASS_COUNT;
        i++
    )
    {
        const int8_t raw =
            outputTensor
                ->data
                .int8[i];


        const float score =
            (
                (int)raw -
                outputTensor
                    ->params
                    .zero_point
            ) *
            outputTensor
                ->params
                .scale;


        lastScores[i] =
            score;


        if (
            score >
            bestScore
        )
        {
            bestScore =
                score;

            bestIndex =
                i;
        }
    }


    lastPredictionIndex =
        bestIndex;


    // --------------------------------------------------
    // Debug
    // --------------------------------------------------

    Serial.println();
    Serial.println(
        "===== TinyML ====="
    );


    Serial.printf(
        "Image: %ux%u JPEG=%u bytes\n",
        width,
        height,
        (unsigned int)jpegSize
    );


    Serial.printf(
        "JPEG decode: %.2f ms\n",
        (decodeEnd -
         decodeStart) /
            1000.0f
    );


    Serial.printf(
        "Preprocess: %.2f ms\n",
        (preprocessEnd -
         preprocessStart) /
            1000.0f
    );


    Serial.printf(
        "Inference: %.2f ms\n",
        lastInferenceTimeMs
    );


    for (
        int i = 0;
        i < CLASS_COUNT;
        i++
    )
    {
        Serial.printf(
            "%s: %.4f\n",
            CLASS_NAMES[i],
            lastScores[i]
        );
    }


    Serial.printf(
        "Prediction: %s (%.2f%%)\n",
        CLASS_NAMES[
            lastPredictionIndex
        ],
        bestScore * 100.0f
    );


    Serial.println(
        "=================="
    );


    return true;
}


// ======================================================
// GETTERS
// ======================================================

bool isTinyMLReady()
{
    return tinymlReady;
}


const char* getPredictionLabel()
{
    if (
        lastPredictionIndex < 0 ||
        lastPredictionIndex >=
            CLASS_COUNT
    )
    {
        return "unknown";
    }


    return CLASS_NAMES[
        lastPredictionIndex
    ];
}


float getPredictionConfidence()
{
    if (
        lastPredictionIndex < 0 ||
        lastPredictionIndex >=
            CLASS_COUNT
    )
    {
        return 0.0f;
    }


    return lastScores[
        lastPredictionIndex
    ];
}


float getPredictionScore(
    uint8_t classIndex
)
{
    if (
        classIndex >=
        CLASS_COUNT
    )
    {
        return 0.0f;
    }


    return lastScores[
        classIndex
    ];
}


float getLastInferenceTimeMs()
{
    return lastInferenceTimeMs;
}