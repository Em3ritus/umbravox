// See panel_dma.h. Register use mirrors ESP-IDF's spi_master on GDMA targets (spi_hal_prepare_data then
// spi_hal_user_start); every SPI2 register touched is put back as Arduino's esp32-hal-spi.c left it.
#include "panel_dma.h"
#include <sdkconfig.h>   // CONFIG_IDF_TARGET_* for the guard below
#if defined(CONFIG_IDF_TARGET_ESP32C5) && (defined(WS_C5_35) || defined(WS_C5_28) || defined(UMBRAVOX_SCAN_ENGINE))
#include <Arduino.h>
#include <esp_memory_utils.h>
#include <esp_private/gdma.h>
#include <hal/dma_types.h>
#include <soc/spi_struct.h>
#include "../ui/row_swap.h"

namespace paneldma {
namespace {
gdma_channel_handle_t ch_ = nullptr;
dma_descriptor_t desc_[2];   // .bss: internal RAM, which the C5's GDMA reaches
bool ok_ = false;
int setupErr_ = -1;

uint32_t timeouts_ = 0, blocks_ = 0;
// A block is under 1 ms on the wire; 20 ms means the transfer stalled: stop using DMA (the CPU path takes over).
inline bool waitDone(spi_dev_t* hw) {
    if (!hw->cmd.usr) return true;
    const uint32_t t0 = micros();
    while (hw->cmd.usr) if (micros() - t0 > 20000) { ++timeouts_; ok_ = false; return false; }
    return true;
}

inline void start(spi_dev_t* hw, dma_descriptor_t* d, uint8_t* buf, uint32_t bytes) {
    d->dw0.size = bytes; d->dw0.length = bytes; d->dw0.suc_eof = 1; d->dw0.err_eof = 0;
    d->dw0.owner = DMA_DESCRIPTOR_BUFFER_OWNER_DMA; d->buffer = buf; d->next = nullptr;
    gdma_reset(ch_);
    hw->dma_conf.dma_afifo_rst = 1; hw->dma_conf.dma_afifo_rst = 0;   // SPI's DMA TX FIFO
    hw->dma_int_clr.dma_outfifo_empty_err_int_clr = 1;
    hw->ms_dlen.ms_data_bitlen = bytes * 8 - 1;
    gdma_start(ch_, reinterpret_cast<intptr_t>(d));
    hw->cmd.update = 1; while (hw->cmd.update) {}
    hw->cmd.usr = 1;
}
}  // namespace

bool begin(const void* scratch) {
    if (ok_) return true;
    if (!esp_ptr_dma_capable(scratch)) { setupErr_ = -2; Serial.println("panel: DMA scratch not DMA-capable; CPU push"); return false; }
    gdma_channel_alloc_config_t cfg{};
    cfg.direction = GDMA_CHANNEL_DIRECTION_TX;
    esp_err_t e = gdma_new_ahb_channel(&cfg, &ch_);
    if (e == ESP_OK) e = gdma_connect(ch_, GDMA_MAKE_TRIGGER(GDMA_TRIG_PERIPH_SPI, 2));
    if (e == ESP_OK) { gdma_strategy_config_t st{}; st.owner_check = true; st.auto_update_desc = true; e = gdma_apply_strategy(ch_, &st); }
    if (e == ESP_OK) { gdma_transfer_config_t tc{}; tc.max_data_burst_size = 16; tc.access_ext_mem = false; e = gdma_config_transfer(ch_, &tc); }
    setupErr_ = (int)e;
    if (e != ESP_OK) {
        Serial.printf("panel: DMA setup failed (%d); CPU push\n", (int)e);
        if (ch_) { gdma_disconnect(ch_); gdma_del_channel(ch_); ch_ = nullptr; }
        return false;
    }
    ok_ = true;
    return true;
}

bool ready() { return ok_; }
uint32_t blocks() { return blocks_; }
uint32_t stalls() { return timeouts_; }
int setupError() { return setupErr_; }

bool push(const uint16_t* back, uint16_t* front, int stride, int x0, int y0, int n, int h, uint8_t* work, size_t workBytes) {
    spi_dev_t* const hw = &GPSPI2;
    const uint32_t rowBytes = (uint32_t)n * 2;
    size_t half = (workBytes / 2) & ~(size_t)3;
    if (half > DMA_DESCRIPTOR_BUFFER_MAX_SIZE_4B_ALIGNED) half = DMA_DESCRIPTOR_BUFFER_MAX_SIZE_4B_ALIGNED;
    const int rowsPer = rowBytes ? (int)(half / rowBytes) : 0;
    if (rowsPer < 1) return false;
    uint8_t* const bufs[2] = { work, work + half };

    const uint32_t userSave = hw->user.val;
    hw->user.usr_miso = 0;      // transmit only: nothing is read into the CPU buffer during the push
    hw->user.usr_mosi = 1;
    hw->dma_conf.dma_tx_ena = 1;
    int y = y0, k = 0; bool inflight = false;
    const int end = y0 + h;
    while (y < end) {
        const int rows = end - y < rowsPer ? end - y : rowsPer;
        uint8_t* b = bufs[k];
        for (int r = 0; r < rows; ++r)   // fill this buffer while the bus sends the other one
            rowswap::copy(back + (y + r) * stride + x0, front + (y + r) * stride + x0, b + r * rowBytes, n);
        if (inflight && !waitDone(hw)) break;
        start(hw, &desc_[k], b, rows * rowBytes);
        inflight = true; k ^= 1; y += rows; ++blocks_;
    }
    if (inflight) waitDone(hw);
    if (!ok_) {   // stalled: stop the SPI transaction and the channel before handing the bus back
        hw->cmd.usr = 0; gdma_stop(ch_);
        Serial.println("panel: DMA push stalled; CPU push from now on");
    }
    // Back to Arduino's state: CPU buffer as the data source, full duplex.
    hw->dma_conf.dma_tx_ena = 0;
    hw->dma_conf.dma_afifo_rst = 1; hw->dma_conf.dma_afifo_rst = 0;
    hw->user.val = userSave;
    hw->cmd.update = 1; while (hw->cmd.update) {}
    return true;
}
}  // namespace paneldma
#else
namespace paneldma {
bool begin(const void*) { return false; }
int setupError() { return -1; }
bool ready() { return false; }
uint32_t blocks() { return 0; }
uint32_t stalls() { return 0; }
bool push(const uint16_t*, uint16_t*, int, int, int, int, int, uint8_t*, size_t) { return false; }
}  // namespace paneldma
#endif
