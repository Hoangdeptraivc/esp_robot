#include "driver/i2s_std.h"

// Khai báo biến toàn cục quản lý kênh I2S (Đặt ở đầu file c hoặc file header)
i2s_chan_handle_t i2s_rx_handle = NULL;

/**
 * @brief  Khởi tạo bộ ngoại vi I2S cho Microphone INMP441
 * @param  bclk_pin: Chân Serial Clock (SCK)
 * @param  ws_pin: Chân Word Select (WS)
 * @param  din_pin: Chân Serial Data (SD)
 * @param  sample_rate: Tần số lấy mẫu (ví dụ: 16000, 44100)
 * @return esp_err_t: ESP_OK nếu thành công, ngược lại báo lỗi
 */
esp_err_t inmp441_i2s_init(int bclk_pin, int ws_pin, int din_pin, uint32_t sample_rate)
{
    // 1. Cấu hình Channel chung (Tự động chọn bộ I2S trống, vai trò Master)
    i2s_chan_config_t chan_cfg = I2S_CHAN_DEFAULT_CONFIG(I2S_NUM_AUTO, I2S_ROLE_MASTER);
    esp_err_t err = i2s_new_channel(&chan_cfg, NULL, &i2s_rx_handle);
    if (err != ESP_OK) return err;

    // 2. Cấu hình chuẩn giao tiếp Philips I2S cho INMP441
    i2s_std_config_t std_cfg = {
        .clk_cfg = I2S_STD_CLK_DEFAULT_CONFIG(sample_rate),
        // INMP441 xuất dữ liệu 24-bit thực tế căn trái trong khung 32-bit slot, cấu hình nhận dạng Mono
        .slot_cfg = I2S_STD_MSB_SLOT_DEFAULT_CONFIG(I2S_DATA_BIT_WIDTH_24BIT, I2S_SLOT_MODE_MONO),
        .gpio_cfg = {
            .mclk = I2S_GPIO_UNUSED,
            .bclk = bclk_pin,
            .ws   = ws_pin,
            .dout = I2S_GPIO_UNUSED,
            .din  = din_pin,
        },
    };

    // 3. Khởi tạo và kích hoạt chạy ngầm DMA
    err = i2s_channel_init_std_mode(i2s_rx_handle, &std_cfg);
    if (err != ESP_OK) return err;

    return i2s_channel_enable(i2s_rx_handle);
}

/**
 * @brief  Đọc dữ liệu Raw âm thanh từ INMP441 và chuẩn hóa về dạng PCM 32-bit chuẩn
 * @note   Hàm này sẽ chặn (Block) task hiện tại cho đến khi nhận đủ số lượng mẫu yêu cầu
 * @param  out_buffer: Con trỏ mảng int32_t để lưu dữ liệu sau khi xử lý dịch bit
 * @param  samples_to_read: Số lượng mẫu (samples) muốn đọc
 * @return int32_t: Số lượng mẫu thực tế đọc được thành công (0 nếu lỗi)
 */
uint32_t inmp441_i2s_read(int32_t *out_buffer, uint32_t samples_to_read)
{
    if (i2s_rx_handle == NULL || out_buffer == NULL) return 0;

    size_t bytes_read = 0;
    uint32_t bytes_to_request = samples_to_read * sizeof(int32_t);

    // Đọc trực tiếp từ bộ đệm DMA phần cứng (Chờ vô thời hạn cho đến khi đủ dữ liệu)
    esp_err_t err = i2s_channel_read(i2s_rx_handle, out_buffer, bytes_to_request, &bytes_read, portMAX_DELAY);
    
    if (err != ESP_OK) return 0;

    uint32_t actual_samples = bytes_read / sizeof(int32_t);

    // Xử lý dịch bit: Đưa dữ liệu 24-bit bị lệch ở bit cao về đúng định dạng số nguyên 32-bit chuẩn
    int32_t *ptr = out_buffer;
    for (uint32_t i = 0; i < actual_samples; i++) {
        *ptr = (*ptr) >> 8;
        ptr++;
    }

    return actual_samples;
}