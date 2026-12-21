#include "person_detect.h"
#include "app_config.h"

#if (AI_ENABLED == 1)
#include "ai_prep.h"
#include "person_detect_model_data.h"
#include "tensorflow/lite/micro/micro_interpreter.h"
#include "tensorflow/lite/micro/micro_mutable_op_resolver.h"
#include "tensorflow/lite/micro/schema/schema_generated.h"
#include "img_converters.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#endif

#if (AI_ENABLED == 1)
namespace {

const char *TAG = "ai";
constexpr int kPersonIndex = 1;
constexpr uint32_t kInputPixels = AI_INPUT_SIZE * AI_INPUT_SIZE;
constexpr size_t kRgbBytes = (size_t)AI_DECODE_W * AI_DECODE_H * 2U;

tflite::MicroInterpreter *s_interp = nullptr;
TfLiteTensor *s_input = nullptr;
uint8_t *s_rgb = nullptr;
uint8_t *s_gray = nullptr;

extern "C" const uint8_t _binary_person_raw_start[];
extern "C" const uint8_t _binary_dog_raw_start[];

/* Chạy mô hình trên ảnh xám 96×96 */
int8_t run_model(const uint8_t *gray)
{
    int8_t pct = -1;
    ai_prep_quantize(gray, s_input->data.int8, kInputPixels);
    if (s_interp->Invoke() == kTfLiteOk) {
        const TfLiteTensor *o = s_interp->output(0);
        const float p = (float)(o->data.int8[kPersonIndex] - o->params.zero_point) * o->params.scale;
        int v = (int)((p * 100.0f) + 0.5f);
        if (v < 0) {
            v = 0;
        } else if (v > 100) {
            v = 100;
        } else {
        }
        pct = (int8_t)v;
    }
    return pct;
}

}  // namespace
#endif

/* Khởi tạo mô hình */
esp_err_t person_init(void)
{
#if (AI_ENABLED == 1)
    if (s_interp != nullptr) {
        return ESP_OK;
    }
    const tflite::Model *model = tflite::GetModel(g_person_detect_model_data);
    if (model->version() != TFLITE_SCHEMA_VERSION) {
        // cppcheck-suppress [misra-c2012-10.1, misra-c2012-10.4]
        ESP_LOGE(TAG, "model schema %d != %d", (int)model->version(), (int)TFLITE_SCHEMA_VERSION);
        return ESP_ERR_INVALID_VERSION;
    }
    uint8_t *arena = static_cast<uint8_t *>(heap_caps_malloc(AI_ARENA_BYTES, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
    s_rgb = static_cast<uint8_t *>(heap_caps_malloc(kRgbBytes, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
    s_gray = static_cast<uint8_t *>(heap_caps_malloc(kInputPixels, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
    if ((arena == nullptr) || (s_rgb == nullptr) || (s_gray == nullptr)) {
        ESP_LOGE(TAG, "no PSRAM for AI");
        heap_caps_free(arena);
        heap_caps_free(s_rgb);
        heap_caps_free(s_gray);
        s_rgb = nullptr;
        s_gray = nullptr;
        return ESP_ERR_NO_MEM;
    }
    static tflite::MicroMutableOpResolver<5> resolver;
    (void)resolver.AddAveragePool2D();
    (void)resolver.AddConv2D();
    (void)resolver.AddDepthwiseConv2D();
    (void)resolver.AddReshape();
    (void)resolver.AddSoftmax();
    static tflite::MicroInterpreter interp(model, resolver, arena, AI_ARENA_BYTES);
    if (interp.AllocateTensors() != kTfLiteOk) {
        ESP_LOGE(TAG, "AllocateTensors failed");
        return ESP_FAIL;
    }
    s_interp = &interp;
    s_input = interp.input(0);
    // cppcheck-suppress [misra-c2012-10.1, misra-c2012-10.4]
    ESP_LOGI(TAG, "model ready, arena used %u of %u bytes", (unsigned)interp.arena_used_bytes(),
             (unsigned)AI_ARENA_BYTES);
    return ESP_OK;
#else
    return ESP_ERR_NOT_SUPPORTED;
#endif
}

/* AI có dùng được không */
bool person_is_available(void)
{
#if (AI_ENABLED == 1)
    return s_interp != nullptr;
#else
    return false;
#endif
}

/* Nhận diện người trên một ảnh JPEG */
esp_err_t person_detect_jpeg(const camera_fb_t *fb, person_result_t *out)
{
    if (out == nullptr) {
        return ESP_ERR_INVALID_ARG;
    }
    out->score_pct = -1;
    out->ms = 0U;
#if (AI_ENABLED == 1)
    if ((fb == nullptr) || (fb->format != PIXFORMAT_JPEG)) {
        return ESP_ERR_INVALID_ARG;
    }
    if (s_interp == nullptr) {
        return ESP_ERR_INVALID_STATE;
    }
    const uint32_t w = (uint32_t)fb->width / 4U;
    const uint32_t h = (uint32_t)fb->height / 4U;
    if ((w == 0U) || (h == 0U) || ((w * h * 2U) > kRgbBytes)) {
        return ESP_ERR_INVALID_SIZE;
    }
    const int64_t t0 = esp_timer_get_time();
    if (!jpg2rgb565_bounded(fb->buf, fb->len, s_rgb, kRgbBytes, JPEG_IMAGE_SCALE_1_4)) {
        return ESP_FAIL;
    }
    ai_prep_rgb565_to_gray(s_rgb, (uint16_t)w, (uint16_t)h, s_gray, (uint16_t)AI_INPUT_SIZE);
    out->score_pct = run_model(s_gray);
    out->ms = (uint32_t)((esp_timer_get_time() - t0) / 1000);
    return (out->score_pct >= 0) ? ESP_OK : ESP_FAIL;
#else
    (void)fb;
    return ESP_ERR_NOT_SUPPORTED;
#endif
}

/* Tự kiểm tra bằng hai ảnh mẫu */
void person_selftest(void)
{
#if (AI_ENABLED == 1)
    if (s_interp == nullptr) {
        return;
    }
    const int64_t t0 = esp_timer_get_time();
    const int8_t person = run_model(_binary_person_raw_start);
    const uint32_t ms = (uint32_t)((esp_timer_get_time() - t0) / 1000);
    vTaskDelay(1);
    const int8_t dog = run_model(_binary_dog_raw_start);
    // cppcheck-suppress [misra-c2012-10.1, misra-c2012-10.4]
    ESP_LOGI(TAG, "AI self-test: person %d%%, dog %d%% (model %u ms)", (int)person, (int)dog, (unsigned)ms);
#endif
}
