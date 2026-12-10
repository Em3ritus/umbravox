// See panel_dma.h. Register use mirrors ESP-IDF's spi_master on GDMA targets (spi_hal_prepare_data then
// spi_hal_user_start); every SPI2 register touched is put back as Arduino's esp32-hal-spi.c left it.
// PRIVATE API: esp_private/gdma.h and raw GPSPI2 fields, checked against ESP-IDF 5.5 (arduino-esp32 3.3.x) only.
#include "panel_dma.h"
#include <sdkconfig.h>   // CONFIG_IDF_TARGET_* for the guard below
#if defined(CONFIG_IDF_TARGET_ESP32C5) && (defined(WS_C5_35) || defined(WS_C5_28))
#include <Arduino.h>
#include <esp_idf_version.h>
#include <esp_memory_utils.h>
#include <esp_private/gdma.h>
#include <hal/dma_types.h>
#include <soc/spi_struct.h>
#include "../ui/dma_plan.h"
#include "../ui/row_swap.h"

static_assert(ESP_IDF_VERSION_MAJOR == 5 && ESP_IDF_VERSION_MINOR == 5,
              "panel_dma uses private GDMA/SPI2 internals checked on ESP-IDF 5.5: re-check them for this framework");

namespace paneldma {
namespace {
gdma_channel_handle_t ch_ = nullptr;
dma_descriptor_t desc_[2];   // .bss: internal RAM, which the C5's GDMA reaches
bool ok_ = false;
int setupErr_ = -1;
uint32_t align_ = 4, timeouts_ = 0, blocks_ = 0;

// Spin until `cond` clears or `us` pass. The final re-read covers a task switch longer than `us` inside the loop.
template <class F> inline bool spinUntil(F busy, uint32_t us) {
    if (!busy()) return true;
    const uint32_t t0 = micros();
    while (busy()) if (micros() - t0 > us) return !busy();
    return true;
}
inline bool applyConfig(spi_dev_t* hw) { hw->cmd.update = 1; return spinUntil([hw] { return hw->cmd.update != 0; }, 1000); }
// A block is under 1 ms on the wire; 20 ms means the transfer stalled.
inline bool waitDone(spi_dev_t* hw) { return spinUntil([hw] { return hw->cmd.usr != 0; }, 20000); }

inline bool start(spi_dev_t* hw, dma_descriptor_t* d, uint8_t* buf, uint32_t bytes) {
    d->dw0.size = bytes; d->dw0.length = bytes; d->dw0.suc_eof = 1; d->dw0.err_eof = 0;
    d->dw0.owner = DMA_DESCRIPTOR_BUFFER_OWNER_DMA; d->buffer = buf; d->next = nullptr;
    gdma_reset(ch_);
    hw->dma_conf.dma_afifo_rst = 1; hw->dma_conf.dma_afifo_rst = 0;   // SPI's DMA TX FIFO
    hw->dma_int_clr.dma_outfifo_empty_err_int_clr = 1;
    hw->ms_dlen.ms_data_bitlen = bytes * 8 - 1;
    gdma_start(ch_, reinterpret_cast<intptr_t>(d));
    if (!applyConfig(hw)) return false;
    hw->cmd.usr = 1;
    return true;
}
}  // namespace

bool begin(const void* scratch, size_t scratchBytes) {
    if (ok_) return true;
    if (!esp_ptr_dma_capable(scratch)) { setupErr_ = -2; Serial.println("panel: DMA scratch not DMA-capable; CPU push"); return false; }
    gdma_channel_alloc_config_t cfg{};
    cfg.direction = GDMA_CHANNEL_DIRECTION_TX;
    esp_err_t e = gdma_new_ahb_channel(&cfg, &ch_);
    if (e == ESP_OK) e = gdma_connect(ch_, GDMA_MAKE_TRIGGER(GDMA_TRIG_PERIPH_SPI, 2));
    if (e == ESP_OK) { gdma_strategy_config_t st{}; st.owner_check = true; st.auto_update_desc = true; e = gdma_apply_strategy(ch_, &st); }
    // No data burst: SPI at 40 MHz needs 5 MB/s, and without burst internal buffers need no more than word alignment
    // (block lengths of narrow windows are only multiples of 4 bytes).
    if (e == ESP_OK) { gdma_transfer_config_t tc{}; tc.max_data_burst_size = 0; tc.access_ext_mem = false; e = gdma_config_transfer(ch_, &tc); }
    size_t intAlign = 0, extAlign = 0;
    if (e == ESP_OK) e = gdma_get_alignment_constraints(ch_, &intAlign, &extAlign);
    setupErr_ = (int)e;
    if (e == ESP_OK) {
        align_ = intAlign < 4 ? 4 : (uint32_t)intAlign;
        if (align_ > 4) setupErr_ = -4;
        else if ((reinterpret_cast<uintptr_t>(scratch) & (align_ - 1)) || dmaplan::blockBytes(scratchBytes, align_, DMA_DESCRIPTOR_BUFFER_MAX_SIZE) < 960)
            setupErr_ = -3;   // misaligned, or a full-width row does not fit a block
    }
    if (setupErr_ != 0) {
        Serial.printf("panel: DMA setup failed (%d, align %u); CPU push\n", setupErr_, (unsigned)intAlign);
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
uint32_t alignment() { return align_; }

Push push(const uint16_t* back, uint16_t* front, int stride, int x0, int y0, int n, int h, uint8_t* work, size_t workBytes) {
    spi_dev_t* const hw = &GPSPI2;
    const size_t rowBytes = (size_t)n * 2;
    const size_t block = dmaplan::blockBytes(workBytes, align_, DMA_DESCRIPTOR_BUFFER_MAX_SIZE);
    const int rowsPer = dmaplan::rowsPerBlock(rowBytes, block);
    if (rowsPer < 1) return Push::NotSent;
    uint8_t* const bufs[2] = { work, work + block };

    const uint32_t userSave = hw->user.val;
    hw->user.usr_miso = 0;      // transmit only: nothing is read into the CPU buffer during the push
    hw->user.usr_mosi = 1;
    hw->dma_conf.dma_tx_ena = 1;
    int y = y0, k = 0; bool inflight = false, stalled = false;
    const int end = y0 + h;
    while (y < end) {
        const int rows = dmaplan::blockRows(y, end, rowsPer);
        uint8_t* b = bufs[k];
        for (int r = 0; r < rows; ++r)   // fill this block while the bus sends the other one
            rowswap::copy(back + (y + r) * stride + x0, front + (y + r) * stride + x0, b + r * rowBytes, n);
        if (inflight && !waitDone(hw)) { stalled = true; break; }
        if (!start(hw, &desc_[k], b, rows * rowBytes)) { stalled = true; inflight = true; break; }
        inflight = true; k ^= 1; y += rows; ++blocks_;
    }
    if (!stalled && inflight && !waitDone(hw)) stalled = true;
    if (stalled) {
        ++timeouts_; ok_ = false;
        // Stop feeding SPI2, then give the transaction a last chance to end. cmd.usr cannot be cleared by software:
        // a peripheral still busy here would hang the SD card and the CPU fallback (both spin on it), so restart.
        gdma_stop(ch_);
        hw->dma_conf.dma_afifo_rst = 1; hw->dma_conf.dma_afifo_rst = 0;
        if (!spinUntil([hw] { return hw->cmd.usr != 0; }, 5000)) {
            Serial.println("panel: DMA push stalled and SPI2 stays busy; restarting");
            Serial.flush();
            esp_restart();
        }
        Serial.println("panel: DMA push stalled; full repaint, CPU push from now on");
    }
    // Back to Arduino's state: CPU buffer as the data source, full duplex.
    hw->dma_conf.dma_tx_ena = 0;
    hw->dma_conf.dma_afifo_rst = 1; hw->dma_conf.dma_afifo_rst = 0;
    hw->user.val = userSave;
    applyConfig(hw);
    return stalled ? Push::Stalled : Push::Sent;
}
}  // namespace paneldma
#else
namespace paneldma {
bool begin(const void*, size_t) { return false; }
bool ready() { return false; }
uint32_t blocks() { return 0; }
uint32_t stalls() { return 0; }
int setupError() { return -1; }
uint32_t alignment() { return 0; }
Push push(const uint16_t*, uint16_t*, int, int, int, int, int, uint8_t*, size_t) { return Push::NotSent; }
}  // namespace paneldma
#endif
