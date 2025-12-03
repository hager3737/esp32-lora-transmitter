#include <driver/gpio.h>
#include <driver/spi_master.h>
#include <esp_intr_alloc.h>
#include <esp_log.h>
#include <freertos/task.h>
#include <string.h>
#include <stdio.h>

#include <sx127x.h>
#include <esp_utils.h>
#include "include/lm75db.h"   // your LM75DB header

static const char *TAG = "sx127x";

sx127x device;

/* TX buffer som fylls i main loopen */
#define TX_MSG_MAX_LEN 32
static char   tx_message[TX_MSG_MAX_LEN];
static size_t tx_message_length = 0;

void tx_callback(sx127x *device) {
  if (tx_message_length == 0) {
    ESP_LOGW(TAG, "TX callback called with empty message, skipping");
    return;
  }

  ESP_ERROR_CHECK(sx127x_tx_set_pa_config(SX127x_PA_PIN_BOOST, 7, device));
  ESP_ERROR_CHECK(sx127x_set_opmod(SX127x_MODE_TX, SX127x_MODULATION_LORA, device));
  ESP_ERROR_CHECK(sx127x_lora_tx_set_for_transmission((const uint8_t *)tx_message, tx_message_length, device));

  ESP_LOGI(TAG, "Sending LoRa payload (%d bytes):", (int)tx_message_length);

  for (size_t i = 0; i < tx_message_length; i++) {
    ESP_LOGI(TAG, "TX Byte %d: 0x%02X (%c)", (int)i, (unsigned char)tx_message[i], tx_message[i]);
  }
}

void app_main() {
  ESP_LOGI(TAG, "starting up");
  sx127x_reset();

  vTaskDelay(100 / portTICK_PERIOD_MS);

  spi_device_handle_t spi_device;
  sx127x_init_spi(&spi_device);

  uint8_t version = sx127x_read_new_register(spi_device, 0x42);
  ESP_LOGI(TAG, "SX1278 Version: 0x%02X", version);

  ESP_ERROR_CHECK(sx127x_create(spi_device, &device));
  ESP_ERROR_CHECK(sx127x_set_opmod(SX127x_MODE_SLEEP, SX127x_MODULATION_LORA, &device));
  ESP_ERROR_CHECK(sx127x_set_frequency(437200012, &device));
  ESP_ERROR_CHECK(sx127x_lora_reset_fifo(&device));
  ESP_ERROR_CHECK(sx127x_set_opmod(SX127x_MODE_STANDBY, SX127x_MODULATION_LORA, &device));
  ESP_ERROR_CHECK(sx127x_lora_set_bandwidth(SX127x_BW_125000, &device));
  ESP_ERROR_CHECK(sx127x_lora_set_implicit_header(NULL, &device));
  ESP_ERROR_CHECK(sx127x_lora_set_modem_config_2(SX127x_SF_9, &device));
  ESP_ERROR_CHECK(sx127x_lora_set_syncword(18, &device));
  ESP_ERROR_CHECK(sx127x_set_preamble_length(8, &device));

  // TX done callback
  sx127x_tx_set_callback(tx_callback, &device);

  ESP_ERROR_CHECK(gpio_install_isr_service(0));  // or ESP_INTR_FLAG_DEFAULT

  // DIO0 interrupt for TX done
  setup_gpio_interrupts((gpio_num_t)DIO0, &device, GPIO_INTR_POSEDGE);

  sx127x_tx_header_t header = {
      .enable_crc  = true,
      .coding_rate = SX127x_CR_4_5
  };
  ESP_ERROR_CHECK(sx127x_lora_tx_set_explicit_header(&header, &device));

  /* LM75DB init */
  if (!lm75db_sensor.init()) {
    ESP_LOGE("MAIN", "Failed to initialize LM75DB.");
    return;
  }

  ESP_LOGI("ESP32", "Setup complete! Starting periodic temperature transmissions");

  while (true) {
    int16_t raw;
    float temp_c;

    if (lm75db_sensor.read_raw(&raw) == 0) {
      temp_c = lm75db_sensor.raw_to_celsius(raw);
      ESP_LOGI("MAIN", "Temperature: %.2f C", temp_c);

      int len = snprintf(tx_message, TX_MSG_MAX_LEN, "%.2f", temp_c);
      if (len < 0) {
        ESP_LOGE("MAIN", "snprintf failed for temperature payload");
      } else {
        if (len > TX_MSG_MAX_LEN) {
          len = TX_MSG_MAX_LEN;
        }
        tx_message_length = (size_t)len;

        ESP_LOGI(TAG, "Scheduling LoRa TX with payload: %s", tx_message);
        ESP_ERROR_CHECK(setup_tx_task(&device, tx_callback));
      }
    } else {
      ESP_LOGE("MAIN", "Failed to read temperature.");
    }

    // 15 sekunders delay
    vTaskDelay(pdMS_TO_TICKS(15000));
  }
}
