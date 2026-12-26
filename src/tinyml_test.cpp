#include <Arduino.h>

#include <algorithm>

#include <Chirale_TensorFlowLite.h>

#include "tensorflow/lite/micro/all_ops_resolver.h"
#include "tensorflow/lite/micro/micro_interpreter.h"
#include "tensorflow/lite/schema/schema_generated.h"

#include "esp_heap_caps.h"
#include "esp_timer.h"

#include "compact_b_int8_model.h"
#include "cucumber_test_image.h"


// ============================================================
// НАСТРОЙКИ МОДЕЛИ
// ============================================================

static constexpr int INPUT_WIDTH = 128;
static constexpr int INPUT_HEIGHT = 128;
static constexpr int INPUT_CHANNELS = 3;

static constexpr size_t INPUT_ELEMENTS =
    INPUT_WIDTH *
    INPUT_HEIGHT *
    INPUT_CHANNELS;


// Пока берём большой запас.
// Позже посмотрим реальный расход памяти.
static constexpr size_t TENSOR_ARENA_SIZE =
    512 * 1024;


static const char* CLASS_NAMES[] =
{
    "cucumber",
    "other",
    "tomato"
};


// ============================================================
// TFLITE OBJECTS
// ============================================================

static const tflite::Model* model = nullptr;

static tflite::MicroInterpreter* interpreter = nullptr;

static TfLiteTensor* input = nullptr;
static TfLiteTensor* output = nullptr;

static uint8_t* tensorArena = nullptr;


// ============================================================
// SETUP
// ============================================================

void setup()
{
    Serial.begin(115200);

    delay(1500);

    Serial.println();
    Serial.println("=================================");
    Serial.println("ESP32-S3 TinyML test");
    Serial.println("=================================");


    // ========================================================
    // PSRAM
    // ========================================================

    Serial.print("PSRAM found: ");

    if (psramFound())
    {
        Serial.println("YES");
    }
    else
    {
        Serial.println("NO");

        while (true)
        {
            delay(1000);
        }
    }


    Serial.print("PSRAM size: ");
    Serial.print(ESP.getPsramSize());
    Serial.println(" bytes");


    // ========================================================
    // TENSOR ARENA В PSRAM
    // ========================================================

    tensorArena =
        static_cast<uint8_t*>(
            heap_caps_malloc(
                TENSOR_ARENA_SIZE,
                MALLOC_CAP_SPIRAM |
                MALLOC_CAP_8BIT
            )
        );


    if (tensorArena == nullptr)
    {
        Serial.println(
            "ERROR: tensor arena allocation failed"
        );

        while (true)
        {
            delay(1000);
        }
    }


    Serial.print("Tensor arena allocated: ");
    Serial.print(TENSOR_ARENA_SIZE);
    Serial.println(" bytes");


    // ========================================================
    // ЗАГРУЖАЕМ МОДЕЛЬ
    // ========================================================

    model = tflite::GetModel(
        g_compact_b_model
    );


    if (
        model->version() !=
        TFLITE_SCHEMA_VERSION
    )
    {
        Serial.print("ERROR: model schema = ");
        Serial.println(model->version());

        Serial.print("Expected schema = ");
        Serial.println(TFLITE_SCHEMA_VERSION);

        while (true)
        {
            delay(1000);
        }
    }


    Serial.println("Model schema OK");


    // ========================================================
    // OP RESOLVER
    // ========================================================

    static tflite::AllOpsResolver resolver;


    // ========================================================
    // INTERPRETER
    // ========================================================

    interpreter =
        new tflite::MicroInterpreter(
            model,
            resolver,
            tensorArena,
            TENSOR_ARENA_SIZE
        );


    TfLiteStatus allocateStatus =
        interpreter->AllocateTensors();


    if (
        allocateStatus !=
        kTfLiteOk
    )
    {
        Serial.println(
            "ERROR: AllocateTensors() failed"
        );

        while (true)
        {
            delay(1000);
        }
    }


    Serial.println("AllocateTensors OK");


    // ========================================================
    // INPUT / OUTPUT
    // ========================================================

    input = interpreter->input(0);
    output = interpreter->output(0);


    Serial.println();
    Serial.println("INPUT");

    Serial.print("bytes: ");
    Serial.println(input->bytes);

    Serial.print("scale: ");
    Serial.println(
        input->params.scale,
        8
    );

    Serial.print("zero point: ");
    Serial.println(
        input->params.zero_point
    );


    Serial.println();
    Serial.println("OUTPUT");

    Serial.print("bytes: ");
    Serial.println(output->bytes);

    Serial.print("scale: ");
    Serial.println(
        output->params.scale,
        8
    );

    Serial.print("zero point: ");
    Serial.println(
        output->params.zero_point
    );


    // ========================================================
    // ПРОВЕРЯЕМ ТИП ВХОДА
    // ========================================================

    if (
        input->type !=
        kTfLiteInt8
    )
    {
        Serial.println(
            "ERROR: model input is not INT8"
        );

        while (true)
        {
            delay(1000);
        }
    }


    // ========================================================
    // ПРОВЕРЯЕМ РАЗМЕР КАРТИНКИ
    // ========================================================

    if (
        g_test_image_len !=
        INPUT_ELEMENTS
    )
    {
        Serial.print(
            "ERROR: image size = "
        );

        Serial.println(
            g_test_image_len
        );

        Serial.print(
            "Expected = "
        );

        Serial.println(
            INPUT_ELEMENTS
        );

        while (true)
        {
            delay(1000);
        }
    }


    // ========================================================
    // КОПИРУЕМ TEST IMAGE В INPUT TENSOR
    // ========================================================

    memcpy(
        input->data.int8,
        g_test_image,
        INPUT_ELEMENTS
    );


    Serial.println();
    Serial.println(
        "Test image copied to input tensor"
    );

    // ========================================================
// WARM-UP
// ========================================================

Serial.println();
Serial.println("Warm-up...");

// Первые несколько запусков не измеряем.
// Они нужны, чтобы система вышла в стабильный режим.
for (int i = 0; i < 3; i++)
{
    // Перед каждым inference заново заполняем input tensor.
    memcpy(
        input->data.int8,
        g_test_image,
        INPUT_ELEMENTS
    );

    if (interpreter->Invoke() != kTfLiteOk)
    {
        Serial.println(
            "ERROR: warm-up Invoke() failed"
        );

        return;
    }
}


// ========================================================
// LATENCY TEST
// ========================================================

static constexpr int TEST_RUNS = 30;

uint32_t times[TEST_RUNS];

uint64_t sumUs = 0;


Serial.println();
Serial.println("Measuring 30 inferences...");


for (int i = 0; i < TEST_RUNS; i++)
{
     memcpy(
        input->data.int8,
        g_test_image,
        INPUT_ELEMENTS
    );
    
    uint64_t startTime =
        esp_timer_get_time();


    TfLiteStatus status =
        interpreter->Invoke();


    uint64_t endTime =
        esp_timer_get_time();


    if (status != kTfLiteOk)
    {
        Serial.println(
            "ERROR: Invoke() failed"
        );

        return;
    }


    times[i] =
        static_cast<uint32_t>(
            endTime - startTime
        );


    sumUs += times[i];


    Serial.print("Run ");
    Serial.print(i + 1);
    Serial.print(": ");

    Serial.print(
        times[i] / 1000.0,
        3
    );

    Serial.println(" ms");
}


// ========================================================
// РЕЗУЛЬТАТ КЛАССИФИКАЦИИ
// ========================================================

Serial.println();
Serial.println("==============================");
Serial.println("RESULT");
Serial.println("==============================");


int bestIndex = 0;

float bestProbability = -1.0f;


for (int i = 0; i < 3; i++)
{
    int8_t rawValue =
        output->data.int8[i];


    float probability =
        (
            static_cast<int>(rawValue)
            -
            output->params.zero_point
        )
        *
        output->params.scale;


    Serial.print(
        CLASS_NAMES[i]
    );

    Serial.print(": ");

    Serial.print(
        probability,
        6
    );

    Serial.print(
        " | raw = "
    );

    Serial.println(
        static_cast<int>(rawValue)
    );


    if (
        probability >
        bestProbability
    )
    {
        bestProbability =
            probability;

        bestIndex = i;
    }
}


    // ========================================================
    // PREDICTION
    // ========================================================

    Serial.println();

    Serial.print(
        "Prediction: "
    );

    Serial.println(
        CLASS_NAMES[bestIndex]
    );


    // ========================================================
    // LATENCY STATISTICS
    // ========================================================

    // Сортируем 30 результатов,
    // чтобы найти медиану, минимум и максимум.
    std::sort(
        times,
        times + TEST_RUNS
    );


    float averageUs =
        static_cast<float>(sumUs)
        / TEST_RUNS;


    float medianUs =
        (
            times[TEST_RUNS / 2 - 1]
            +
            times[TEST_RUNS / 2]
        )
        / 2.0f;


    Serial.println();
    Serial.println("==============================");
    Serial.println("LATENCY STATISTICS");
    Serial.println("==============================");


    Serial.print("Average: ");

    Serial.print(
        averageUs / 1000.0f,
        3
    );

    Serial.println(" ms");


    Serial.print("Median: ");

    Serial.print(
        medianUs / 1000.0f,
        3
    );

    Serial.println(" ms");


    Serial.print("Min: ");

    Serial.print(
        times[0] / 1000.0f,
        3
    );

    Serial.println(" ms");


    Serial.print("Max: ");

    Serial.print(
        times[TEST_RUNS - 1] / 1000.0f,
        3
    );

    Serial.println(" ms");

    // ========================================================
    // MEMORY
    // ========================================================

    Serial.println();

    Serial.print(
        "Free internal heap: "
    );

    Serial.println(
        ESP.getFreeHeap()
    );


    Serial.print(
        "Free PSRAM: "
    );

    Serial.println(
        ESP.getFreePsram()
    );


    Serial.println();
    Serial.println(
        "TinyML test finished."
    );
}


// ============================================================
// LOOP
// ============================================================

void loop()
{
    // Пока inference запускаем только один раз в setup().
    //
    // Это специально:
    // сначала проверяем корректность результата и latency.

    delay(1000);
}