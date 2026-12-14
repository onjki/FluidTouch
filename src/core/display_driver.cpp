#include "core/display_driver.h"
#include "diag/diag_console.h"
#include "core/reliability.h"
#include <esp_heap_caps.h>
#include <Wire.h>

#if defined(HARDWARE_P4_7) || defined(HARDWARE_P4_101)
// ESP32-P4 specific includes for MIPI-DSI display
#include "esp_lcd_ek79007.h"
#include <driver/gpio.h>
#include <driver/ledc.h>
#include <esp_cache.h>
#include <esp_lcd_mipi_dsi.h>
#include <esp_lcd_panel_ops.h>
#include <esp_ldo_regulator.h>
#include <esp_idf_version.h>
#include <string.h>
#else
// ESP32-S3 uses LovyanGFX

// LovyanGFX constructor
LGFX::LGFX(void) {
    {
        auto cfg = _bus_instance.config();
        cfg.panel = &_panel_instance;
        
#ifdef HARDWARE_ADVANCE
        // Advance: IPS LCD (800x480) - Per Elecrow official example
        cfg.pin_d0  = GPIO_NUM_21; // B0
        cfg.pin_d1  = GPIO_NUM_47; // B1
        cfg.pin_d2  = GPIO_NUM_48; // B2
        cfg.pin_d3  = GPIO_NUM_45; // B3
        cfg.pin_d4  = GPIO_NUM_38; // B4
        
        cfg.pin_d5  = GPIO_NUM_9;  // G0
        cfg.pin_d6  = GPIO_NUM_10; // G1
        cfg.pin_d7  = GPIO_NUM_11; // G2
        cfg.pin_d8  = GPIO_NUM_12; // G3
        cfg.pin_d9  = GPIO_NUM_13; // G4
        cfg.pin_d10 = GPIO_NUM_14; // G5
        
        cfg.pin_d11 = GPIO_NUM_7;  // R0
        cfg.pin_d12 = GPIO_NUM_17; // R1
        cfg.pin_d13 = GPIO_NUM_18; // R2
        cfg.pin_d14 = GPIO_NUM_3;  // R3
        cfg.pin_d15 = GPIO_NUM_46; // R4

        cfg.pin_henable = GPIO_NUM_42;
        cfg.pin_vsync   = GPIO_NUM_41;
        cfg.pin_hsync   = GPIO_NUM_40;
        cfg.pin_pclk    = GPIO_NUM_39;
        cfg.freq_write  = 18000000;  // 18MHz - stable with IDF 5.3

        cfg.hsync_polarity    = 1;  // Different from Basic!
        cfg.hsync_front_porch = 8;
        cfg.hsync_pulse_width = 4;
        cfg.hsync_back_porch  = 8;
        
        cfg.vsync_polarity    = 1;  // Different from Basic!
        cfg.vsync_front_porch = 8;
        cfg.vsync_pulse_width = 4;
        cfg.vsync_back_porch  = 8;

        cfg.pclk_active_neg   = 0;  // Not explicitly set in example, using default
        cfg.de_idle_high      = 0;
        cfg.pclk_idle_high    = 1;  // Set to 1 per Elecrow example
#else
        // Basic: TN LCD (800x480)
        cfg.pin_d0  = GPIO_NUM_15; // B0
        cfg.pin_d1  = GPIO_NUM_7;  // B1
        cfg.pin_d2  = GPIO_NUM_6;  // B2
        cfg.pin_d3  = GPIO_NUM_5;  // B3
        cfg.pin_d4  = GPIO_NUM_4;  // B4
        
        cfg.pin_d5  = GPIO_NUM_9;  // G0
        cfg.pin_d6  = GPIO_NUM_46; // G1
        cfg.pin_d7  = GPIO_NUM_3;  // G2
        cfg.pin_d8  = GPIO_NUM_8;  // G3
        cfg.pin_d9  = GPIO_NUM_16; // G4
        cfg.pin_d10 = GPIO_NUM_1;  // G5
        
        cfg.pin_d11 = GPIO_NUM_14; // R0
        cfg.pin_d12 = GPIO_NUM_21; // R1
        cfg.pin_d13 = GPIO_NUM_47; // R2
        cfg.pin_d14 = GPIO_NUM_48; // R3
        cfg.pin_d15 = GPIO_NUM_45; // R4

        cfg.pin_henable = GPIO_NUM_41;
        cfg.pin_vsync   = GPIO_NUM_40;
        cfg.pin_hsync   = GPIO_NUM_39;
        cfg.pin_pclk    = GPIO_NUM_0;
        cfg.freq_write  = 14000000;  // 14MHz - matching Advance

        cfg.hsync_polarity    = 0;
        cfg.hsync_front_porch = 40;
        cfg.hsync_pulse_width = 48;
        cfg.hsync_back_porch  = 40;
        
        cfg.vsync_polarity    = 0;
        cfg.vsync_front_porch = 1;
        cfg.vsync_pulse_width = 31;
        cfg.vsync_back_porch  = 13;

        cfg.pclk_active_neg   = 1;
        cfg.de_idle_high      = 0;
        cfg.pclk_idle_high    = 0;
#endif

        _bus_instance.config(cfg);
    }
    
    {
        auto cfg = _panel_instance.config();
        cfg.memory_width  = SCREEN_WIDTH;
        cfg.memory_height = SCREEN_HEIGHT;
        cfg.panel_width  = SCREEN_WIDTH;
        cfg.panel_height = SCREEN_HEIGHT;
        cfg.offset_x = 0;
        cfg.offset_y = 0;
        _panel_instance.config(cfg);
    }
    
#ifdef HARDWARE_ADVANCE
    // Enable PSRAM usage for Advance hardware (per Elecrow example)
    {
        auto cfg = _panel_instance.config_detail();
        cfg.use_psram = 1;
        _panel_instance.config_detail(cfg);
    }
#endif
    
    _panel_instance.setBus(&_bus_instance);
    setPanel(&_panel_instance);
    
    // Configure GT911 touch panel
    {
        auto cfg = _touch_instance.config();
        cfg.x_min      = 0;
        cfg.x_max      = 799;
        cfg.y_min      = 0;
        cfg.y_max      = 479;
        cfg.pin_int    = -1;   // Not used
        cfg.bus_shared = true;
        cfg.offset_rotation = 0;

#ifdef HARDWARE_ADVANCE
        // Advance: Touch on different I2C pins
        cfg.i2c_port   = 0;
        cfg.i2c_addr   = 0x5D;
        cfg.pin_sda    = TOUCH_SDA;  // GPIO 15
        cfg.pin_scl    = TOUCH_SCL;  // GPIO 16
        cfg.pin_rst    = -1;  // Reset handled by STC8H1K28 via I2C
        cfg.freq       = 400000;     // Keep 400kHz - works well on Advance
#else
        // Basic: Touch I2C configuration
        cfg.i2c_port   = 0;
        cfg.i2c_addr   = 0x5D;
        cfg.pin_sda    = TOUCH_SDA;  // GPIO 19
        cfg.pin_scl    = TOUCH_SCL;  // GPIO 20
        cfg.pin_rst    = TOUCH_RST;  // GPIO 38 - Required for proper GT911 reset
        cfg.freq       = 100000;     // 100kHz for better compatibility (was 400kHz)
#endif

        _touch_instance.config(cfg);
        _panel_instance.setTouch(&_touch_instance);
    }
}

// DisplayDriver constructor
DisplayDriver::DisplayDriver() : disp(nullptr), disp_draw_buf(nullptr), disp_draw_buf2(nullptr), current_rotation(0), ready(false), backlight_percent(0) {
}

// Initialize display
bool DisplayDriver::init() {
    // Initialize I2C bus first (shared by backlight and touch on Advance)
    // Touch driver will call Wire.begin() again but that's safe if already initialized
    
    // Initialize backlight based on hardware variant
#ifdef BACKLIGHT_PWM
    // Basic: PWM backlight - configure but keep OFF until screen is cleared
    pinMode(2, OUTPUT);
    ledcAttach(2, 300, 8);  // IDF 5.3: attach PWM to pin 2, 300Hz, 8-bit resolution
    ledcWrite(2, 0);  // Start with backlight OFF
    Serial.println("Backlight configured (OFF)");
    
#elif defined(BACKLIGHT_I2C)
    // Advance: I2C backlight controller (STC8H1K28 at address 0x30)
    // No GPIO manipulation - backlight controlled purely via I2C
    Serial.println("Initializing Advance hardware (I2C backlight control)...");
    
    // NOTE: Do NOT call Wire.begin() here - LovyanGFX will initialize the I2C bus
    // for the touch panel first, then we can use it for STC8H1K28 communication
    
    // We'll initialize the backlight AFTER LovyanGFX init
#else
    #error "No backlight type defined! Use -DBACKLIGHT_PWM or -DBACKLIGHT_I2C"
#endif
    
    // Initialize LovyanGFX (this will initialize I2C for touch panel)
    lcd.init();
    lcd.setColorDepth(16);
    lcd.setBrightness(255);
    lcd.fillScreen(0x0000);  // Clear screen to black
    
#ifdef BACKLIGHT_PWM
    // Wait for fillScreen to complete before turning on backlight
    // This prevents the garbled flash of old frame buffer contents
    delay(50);
    
    // Now turn on backlight after screen is cleared
    ledcWrite(2, 255);  // Pin 2, not channel
    Serial.println("Backlight ON (PWM)");
    
    // Verify GT911 touch controller is present on Basic hardware
    Serial.println("Verifying GT911 touch controller...");
    Wire.begin(TOUCH_SDA, TOUCH_SCL);
    Wire.setClock(100000);  // 100kHz for better compatibility
    Wire.setTimeOut(100);   // Prevent hangs
    delay(50);  // Allow I2C to stabilize
    
    // Scan I2C bus to confirm GT911 is responsive
    bool gt911_found = false;
    Wire.beginTransmission(GT911_ADDR);
    if (Wire.endTransmission() == 0) {
        gt911_found = true;
        Serial.printf("  GT911 found at 0x%02X (Primary address)\n", GT911_ADDR);
    } else {
        // Try alternate address 0x14
        Wire.beginTransmission(0x14);
        if (Wire.endTransmission() == 0) {
            gt911_found = true;
            Serial.printf("  GT911 found at 0x14 (Alternate address)\n");
        }
    }
    
    if (gt911_found) {
        Serial.println("  GT911 verification: SUCCESS");
    } else {
        Serial.println("  WARNING: GT911 not responding on I2C bus!");
        Serial.println("  Touch may not work. Check connections and reset pin.");
    }
#endif
    
#ifdef BACKLIGHT_I2C
    // Now initialize STC8H1K28 backlight (I2C already initialized by LovyanGFX)
    Wire.setClock(100000);  // 100kHz for compatibility
    Wire.setTimeOut(100);   // Prevent hangs
    delay(50);  // Give I2C time to stabilize
    
#ifdef HARDWARE_ADVANCE_V12
    // v1.2: Simpler backlight control via STC8H1K28
    // v1.2 uses 0x05-0x10 range (0x05=off, 0x10=max brightness)
    Serial.println("Initializing Advance v1.2 backlight...");
    Wire.beginTransmission(0x30);
    Wire.write(0x10);  // Maximum brightness
    uint8_t initResult = Wire.endTransmission();
    Serial.printf("  v1.2 backlight result: %d\n", initResult);
    delay(100);  // Give GT911 time to initialize
#else
    // v1.3: Full STC8H1K28 initialization with GT911 reset handling
    // Wake STC8H1K28 microcontroller (per Elecrow example)
    Serial.println("Initializing Advance v1.3 backlight...");
    Serial.println("Waking STC8H1K28 microcontroller...");
    Wire.beginTransmission(0x30);
    Wire.write(0x19);  // Wake command
    uint8_t wakeError = Wire.endTransmission();
    Serial.printf("  Wake result: %d\n", wakeError);
    delay(10);
    
    // STC8H1K28 handles GT911 reset internally - no GPIO manipulation needed
    // Just send configuration commands
    Serial.println("Configuring STC8H1K28 for GT911 reset...");
    
    // Send reset command sequence to STC8H1K28
    Wire.beginTransmission(0x30);
    Wire.write(0x10);  // Config command 1
    Wire.endTransmission();
    delay(10);
    
    Wire.beginTransmission(0x30);
    Wire.write(0x18);  // Config command 2  
    Wire.endTransmission();
    delay(100);  // Give GT911 time to initialize after STC8H1K28 reset
#endif
    
    // Scan I2C to confirm GT911 is present
    Serial.println("Scanning I2C for GT911...");
    int deviceCount = 0;
    bool gt911_found = false;
    for (uint8_t addr = 1; addr < 127; addr++) {
        Wire.beginTransmission(addr);
        if (Wire.endTransmission() == 0) {
            Serial.printf("  Found device at 0x%02X\n", addr);
            if (addr == 0x5D || addr == 0x14) gt911_found = true;
            deviceCount++;
        }
        delay(1);
    }
    Serial.printf("Found %d I2C device(s), GT911: %s\n", deviceCount, gt911_found ? "YES" : "NO");
    
    // Turn on backlight via STC8H1K28
    Serial.println("Enabling backlight via STC8H1K28...");
    
#ifdef HARDWARE_ADVANCE_V12
    // v1.2: 0x05-0x10 range (0x05=off, 0x10=max)
    Wire.beginTransmission(0x30);
    Wire.write(0x10);  // Maximum brightness
    uint8_t blResult = Wire.endTransmission();
    Serial.printf("  v1.2 brightness: %d\n", blResult);
#else
    // v1.3: 0x00-0xF5 range (0x00=max, 0xF5=off)
    Wire.beginTransmission(0x30);
    Wire.write(0x00);  // Maximum brightness
    uint8_t blResult = Wire.endTransmission();
    Serial.printf("  v1.3 brightness: %d\n", blResult);
    delay(10);
    
    // Also try the "buzzer off" command
    Wire.beginTransmission(0x30);
    Wire.write(0xF7);  // 247 = buzzer off (per docs)
    Wire.endTransmission();
#endif
    delay(10);
    
    Serial.println("Backlight initialization complete");
#endif
    
    // Initialize LVGL
    lv_init();
    
    // Allocate display buffers in PSRAM (dual buffering for smooth rendering)
    uint32_t buf_size = SCREEN_WIDTH * BUFFER_LINES;
    disp_draw_buf = (lv_color_t *)heap_caps_malloc(buf_size * sizeof(lv_color_t), MALLOC_CAP_SPIRAM);
    disp_draw_buf2 = (lv_color_t *)heap_caps_malloc(buf_size * sizeof(lv_color_t), MALLOC_CAP_SPIRAM);
    
    if (!disp_draw_buf || !disp_draw_buf2) {
        Serial.println("ERROR: Failed to allocate display buffers in PSRAM!");
        return false;
    }
    
    Serial.printf("Display buffers allocated in PSRAM: 2 x %lu bytes\n", buf_size * sizeof(lv_color_t));
    
    // Create LVGL display
    disp = lv_display_create(SCREEN_WIDTH, SCREEN_HEIGHT);
    lv_display_set_flush_cb(disp, my_disp_flush);
    lv_display_set_buffers(disp, disp_draw_buf, disp_draw_buf2, buf_size * sizeof(lv_color_t), LV_DISPLAY_RENDER_MODE_PARTIAL);
    
    // Store lcd instance in display user data for flush callback
    lv_display_set_user_data(disp, &lcd);
    backlight_percent = 100;
    ready = true;
    return true;
}

// LVGL flush callback
void DisplayDriver::my_disp_flush(lv_display_t *disp, const lv_area_t *area, uint8_t *px_map) {
    LGFX *lcd = (LGFX *)lv_display_get_user_data(disp);
    
    uint32_t w = lv_area_get_width(area);
    uint32_t h = lv_area_get_height(area);
    
    uint32_t t0 = micros();
    lv_draw_sw_rgb565_swap(px_map, w * h);
    lcd->pushImageDMA(area->x1, area->y1, w, h, (uint16_t *)px_map);
    Reliability::noteFrame();
    diagNoteFlush(w * h, micros() - t0);

    lv_display_flush_ready(disp);
}

// Backlight control methods
void DisplayDriver::setBacklight(uint8_t brightness_percent) {
    // Clamp to valid percentage range
    if (brightness_percent > 100) brightness_percent = 100;
    backlight_percent = brightness_percent;

    // Convert percentage (0-100) to hardware value (0-255)
    uint8_t hw_value = (brightness_percent * 255) / 100;
    
#ifdef BACKLIGHT_PWM
    // Basic: PWM backlight on GPIO2
    ledcWrite(2, hw_value);  // Pin 2, not channel
#elif defined(BACKLIGHT_I2C)
    // Advance: I2C backlight controller (STC8H1K28 at address 0x30)
    uint8_t i2c_value;
#ifdef HARDWARE_ADVANCE_V12
    // v1.2: 0x05-0x10 range (0x05=off, 0x10=max brightness)
    // Map 0-255 to 0x05-0x10 (5-16 decimal)
    i2c_value = 5 + ((hw_value * 11) / 255);
#else
    // v1.3: 0x00-0xF5 range (0x00=max, 0xF5=off)
    i2c_value = 245 - ((hw_value * 245) / 255);
#endif
    Wire.beginTransmission(0x30);
    Wire.write(i2c_value);
    Wire.endTransmission();
#endif
    Serial.printf("Backlight set to: %d%% (hw=%d)\n", brightness_percent, hw_value);
}

void DisplayDriver::setBacklightOn() {
    setBacklight(255);
}

void DisplayDriver::setBacklightOff() {
#ifdef BACKLIGHT_PWM
    // Basic: PWM backlight on GPIO2
    ledcWrite(2, 0);  // Pin 2, not channel
    Serial.println("Backlight OFF (PWM)");
#elif defined(BACKLIGHT_I2C)
    // Advance: I2C backlight controller (STC8H1K28 at address 0x30)
#ifdef HARDWARE_ADVANCE_V12
    // v1.2: Send 0x05 for off
    Wire.beginTransmission(0x30);
    Wire.write(0x05);
    Wire.endTransmission();
    Serial.println("Backlight OFF (I2C v1.2)");
#else
    // v1.3: Send 0xF5 for off
    Wire.beginTransmission(0x30);
    Wire.write(0xF5);
    Wire.endTransmission();
    Serial.println("Backlight OFF (I2C v1.3)");
#endif
#endif
}

void DisplayDriver::powerDown() {
    Serial.println("DisplayDriver: Powering down display for deep sleep...");
    
    // Only turn off backlight - do NOT send GT911 sleep command or reconfigure GPIOs
    // The GT911 touch controller on Basic hardware has no reset pin, so if we put it
    // to sleep (register 0x8040 = 0x05), it cannot be woken after ESP32 deep sleep.
    // Leaving GT911 in normal mode allows it to wake naturally when ESP32 wakes.
    // (Advance hardware works either way because STC8H1K28 handles GT911 reset independently)
    setBacklightOff();
    
    Serial.println("  Display powered down (backlight off only)");
}

// Set display rotation (0 = normal, 2 = 180 degrees)
void DisplayDriver::setRotation(uint8_t rotation) {
    // Only support 0 (normal) and 2 (180 degrees)
    if (rotation != 0 && rotation != 2) {
        Serial.printf("Invalid rotation %d, must be 0 or 2\n", rotation);
        return;
    }
    
    current_rotation = rotation;
    lcd.setRotation(rotation);
    Serial.printf("Display rotation set to %d degrees\n", rotation * 90);
}

// Get current display rotation
uint8_t DisplayDriver::getRotation() const {
    return current_rotation;
}

#endif // !HARDWARE_P4_7 && !HARDWARE_P4_101

#if defined(HARDWARE_P4_7) || defined(HARDWARE_P4_101)
// ============================================================================
// ESP32-P4 Display Driver Implementation (MIPI-DSI)
// ============================================================================

#define BL_LEDC_TIMER LEDC_TIMER_1
#define BL_LEDC_CH    LEDC_CHANNEL_1

static uint16_t* s_dpi_fb = nullptr;
static bool s_bl_ledc_ready = false;
static esp_ldo_channel_handle_t ldo_mipi_phy = nullptr;
static esp_lcd_dsi_bus_handle_t dsi_bus = nullptr;
static esp_lcd_panel_io_handle_t dbi_io = nullptr;
static esp_lcd_panel_handle_t panel_handle = nullptr;

// Cache sync helper for DMA
static void syncRangeC2M(const void* start_ptr, size_t byte_len) {
    if (!start_ptr || byte_len == 0) {
        return;
    }
    const uintptr_t align = 128;
    uintptr_t raw_addr = (uintptr_t)start_ptr;
    uintptr_t aligned_addr = raw_addr & ~(align - 1);
    size_t head_pad = (size_t)(raw_addr - aligned_addr);
    size_t aligned_len = ((byte_len + head_pad + align - 1) / align) * align;

    esp_cache_msync(
        (void*)aligned_addr,
        aligned_len,
        ESP_CACHE_MSYNC_FLAG_DIR_C2M
    );
}

// Fill DPI framebuffer with solid color
static void fillDpiFramebuffer(uint16_t rgb565_color) {
    if (!s_dpi_fb) {
        return;
    }
    size_t total_pixels = (size_t)SCREEN_WIDTH * SCREEN_HEIGHT;
    for (size_t i = 0; i < total_pixels; i++) {
        s_dpi_fb[i] = rgb565_color;
    }
    syncRangeC2M(s_dpi_fb, total_pixels * sizeof(uint16_t));
}

// Initialize backlight PWM
static esp_err_t initBacklightLedc() {
    if (s_bl_ledc_ready) {
        return ESP_OK;
    }

    // Elecrow Lesson07 drives the backlight with PWM on GPIO 31 only
    // (30 kHz, active high). No separate backlight-power GPIO is in that example.
    ledc_channel_config_t bl_ch = {};
    bl_ch.gpio_num = (gpio_num_t)LCD_BL_PIN;
    bl_ch.speed_mode = LEDC_LOW_SPEED_MODE;
    bl_ch.channel = BL_LEDC_CH;
    bl_ch.intr_type = LEDC_INTR_DISABLE;
    bl_ch.timer_sel = BL_LEDC_TIMER;
    bl_ch.duty = 0;
    bl_ch.hpoint = 0;
    bl_ch.flags.output_invert = 0;

    ledc_timer_config_t bl_timer = {};
    bl_timer.speed_mode = LEDC_LOW_SPEED_MODE;
    bl_timer.duty_resolution = LEDC_TIMER_10_BIT;
    bl_timer.timer_num = BL_LEDC_TIMER;
    bl_timer.freq_hz = LCD_BL_PWM_HZ;
    bl_timer.clk_cfg = LEDC_AUTO_CLK;

    esp_err_t err = ledc_timer_config(&bl_timer);
    if (err != ESP_OK) {
        return err;
    }
    err = ledc_channel_config(&bl_ch);
    if (err != ESP_OK) {
        return err;
    }

    s_bl_ledc_ready = true;
    return ESP_OK;
}

// P4-specific DisplayDriver constructor
DisplayDriver::DisplayDriver()
    : disp(nullptr),
      disp_draw_buf(nullptr),
      disp_draw_buf2(nullptr),
      current_rotation(0),
      ready(false),
      backlight_percent(0) {
}

// P4-specific init
bool DisplayDriver::init() {
    Serial.println("Initializing Elecrow ESP32-P4 via EK79007 MIPI-DSI (1024x600)...");
    s_dpi_fb = nullptr;

    // Initialize backlight (off initially)
    esp_err_t err = initBacklightLedc();
    if (err != ESP_OK) {
        Serial.printf("ERROR: Backlight LEDC init failed: %s\n", esp_err_to_name(err));
        return false;
    }
    setBacklightOff();

    // Enable MIPI PHY LDO (channel 3, 2.5V)
    esp_ldo_channel_config_t ldo_cfg = {};
    ldo_cfg.chan_id = 3;
    ldo_cfg.voltage_mv = 2500;
    err = esp_ldo_acquire_channel(&ldo_cfg, &ldo_mipi_phy);
    if (err != ESP_OK) {
        Serial.printf("ERROR: Failed to enable MIPI DSI PHY LDO: %s\n", esp_err_to_name(err));
        return false;
    }

    // Create MIPI DSI bus
    esp_lcd_dsi_bus_config_t bus_cfg = EK79007_PANEL_BUS_DSI_2CH_CONFIG();
    err = esp_lcd_new_dsi_bus(&bus_cfg, &dsi_bus);
    if (err != ESP_OK) {
        Serial.printf("ERROR: esp_lcd_new_dsi_bus failed: %s\n", esp_err_to_name(err));
        return false;
    }

    // Create MIPI DBI IO
    esp_lcd_dbi_io_config_t dbi_cfg = EK79007_PANEL_IO_DBI_CONFIG();
    err = esp_lcd_new_panel_io_dbi(dsi_bus, &dbi_cfg, &dbi_io);
    if (err != ESP_OK) {
        Serial.printf("ERROR: esp_lcd_new_panel_io_dbi failed: %s\n", esp_err_to_name(err));
        return false;
    }

    // Create MIPI DPI panel config
    esp_lcd_dpi_panel_config_t dpi_cfg = {};
    dpi_cfg.virtual_channel = 0;
    dpi_cfg.dpi_clk_src = MIPI_DSI_DPI_CLK_SRC_DEFAULT;
    dpi_cfg.dpi_clock_freq_mhz = LCD_DPI_MHZ;
#if ESP_IDF_VERSION >= ESP_IDF_VERSION_VAL(6, 0, 0)
    dpi_cfg.in_color_format = LCD_COLOR_FMT_RGB565;
#else
    dpi_cfg.pixel_format = LCD_COLOR_PIXEL_FORMAT_RGB565;
#endif
    dpi_cfg.num_fbs = 1;
    dpi_cfg.video_timing.h_size = SCREEN_WIDTH;
    dpi_cfg.video_timing.v_size = SCREEN_HEIGHT;
    dpi_cfg.video_timing.hsync_pulse_width = LCD_HPW;
    dpi_cfg.video_timing.hsync_back_porch = LCD_HBP;
    dpi_cfg.video_timing.hsync_front_porch = LCD_HFP;
    dpi_cfg.video_timing.vsync_pulse_width = LCD_VPW;
    dpi_cfg.video_timing.vsync_back_porch = LCD_VBP;
    dpi_cfg.video_timing.vsync_front_porch = LCD_VFP;
    dpi_cfg.flags.use_dma2d = false;

    // Create EK79007 vendor config
    ek79007_vendor_config_t vendor_cfg = {};
    vendor_cfg.init_cmds = nullptr;
    vendor_cfg.init_cmds_size = 0;
    vendor_cfg.mipi_config.dsi_bus = dsi_bus;
    vendor_cfg.mipi_config.dpi_config = &dpi_cfg;
    vendor_cfg.mipi_config.lane_num = 2;

    // Create EK79007 panel
    esp_lcd_panel_dev_config_t panel_dev_cfg = {};
    panel_dev_cfg.reset_gpio_num = LCD_RST_PIN;
    panel_dev_cfg.rgb_ele_order = LCD_RGB_ELEMENT_ORDER_RGB;
    panel_dev_cfg.bits_per_pixel = 16;
    panel_dev_cfg.vendor_config = &vendor_cfg;

    err = esp_lcd_new_panel_ek79007(dbi_io, &panel_dev_cfg, &panel_handle);
    if (err != ESP_OK) {
        Serial.printf("ERROR: esp_lcd_new_panel_ek79007 failed: %s\n", esp_err_to_name(err));
        return false;
    }

    // Reset and initialize panel
    err = esp_lcd_panel_reset(panel_handle);
    if (err != ESP_OK) {
        Serial.printf("ERROR: esp_lcd_panel_reset failed: %s\n", esp_err_to_name(err));
        return false;
    }

    err = esp_lcd_panel_init(panel_handle);
    if (err != ESP_OK) {
        Serial.printf("ERROR: esp_lcd_panel_init failed: %s\n", esp_err_to_name(err));
        return false;
    }

    // Get framebuffer
    void* fb_ptr = nullptr;
    err = esp_lcd_dpi_panel_get_frame_buffer(panel_handle, 1, &fb_ptr);
    if (err != ESP_OK || !fb_ptr) {
        Serial.printf("ERROR: esp_lcd_dpi_panel_get_frame_buffer failed: %s\n", esp_err_to_name(err));
        return false;
    }
    s_dpi_fb = (uint16_t*)fb_ptr;
    Serial.printf("DPI framebuffer acquired at %p\n", s_dpi_fb);

    // Clear screen to black
    fillDpiFramebuffer(0x0000);
    
    // Turn on backlight
    setBacklight(100);

    // Initialize LVGL
    lv_init();
    
    // Partial stripes in PSRAM. The panel's own DPI framebuffer is full-frame.
    uint32_t buf_lines = BUFFER_LINES;
    uint32_t buf_bytes = (uint32_t)SCREEN_WIDTH * buf_lines * sizeof(uint16_t);

    disp_draw_buf = (lv_color_t*)heap_caps_aligned_alloc(128, buf_bytes, MALLOC_CAP_SPIRAM);
    disp_draw_buf2 = (lv_color_t*)heap_caps_aligned_alloc(128, buf_bytes, MALLOC_CAP_SPIRAM);

    if (!disp_draw_buf || !disp_draw_buf2) {
        Serial.println("ERROR: Failed to allocate LVGL PSRAM draw buffers!");
        return false;
    }

    Serial.printf("LVGL buffers allocated in PSRAM: 2 x %lu bytes\n", (unsigned long)buf_bytes);

    // Create LVGL display
    disp = lv_display_create(SCREEN_WIDTH, SCREEN_HEIGHT);
    lv_display_set_color_format(disp, LV_COLOR_FORMAT_RGB565);
    lv_display_set_flush_cb(disp, my_disp_flush);
    lv_display_set_buffers(disp, disp_draw_buf, disp_draw_buf2, buf_bytes, LV_DISPLAY_RENDER_MODE_PARTIAL);
    lv_display_set_user_data(disp, this);

    Serial.println("Elecrow P4 EK79007 display initialized successfully (1024x600)");
    ready = true;
    return true;
}

// P4-specific flush callback
void DisplayDriver::my_disp_flush(lv_display_t* disp, const lv_area_t* area, uint8_t* px_map) {
    DisplayDriver* self = (DisplayDriver*)lv_display_get_user_data(disp);
    if (!self || !s_dpi_fb) {
        lv_display_flush_ready(disp);
        return;
    }

    uint32_t t0 = micros();
    const int x1 = area->x1;
    const int y1 = area->y1;
    const int x2 = area->x2;
    const int y2 = area->y2;
    const int w = x2 - x1 + 1;
    const int h = y2 - y1 + 1;
    const uint16_t* src = (const uint16_t*)px_map;

    int sync_y_start = 0;
    int sync_y_end = 0;

    if (self->current_rotation == 2) {
        // 180-degree rotation
        for (int row = 0; row < h; row++) {
            int dst_y = (SCREEN_HEIGHT - 1) - (y1 + row);
            uint16_t* dst_row = s_dpi_fb + (size_t)dst_y * SCREEN_WIDTH;
            const uint16_t* src_row = src + (size_t)row * w;
            for (int col = 0; col < w; col++) {
                int dst_x = (SCREEN_WIDTH - 1) - (x1 + col);
                dst_row[dst_x] = src_row[col];
            }
        }
        sync_y_start = (SCREEN_HEIGHT - 1) - y2;
        sync_y_end = (SCREEN_HEIGHT - 1) - y1 + 1;
    } else {
        // Normal orientation
        for (int row = 0; row < h; row++) {
            uint16_t* dst = s_dpi_fb + (size_t)(y1 + row) * SCREEN_WIDTH + x1;
            memcpy(dst, src + (size_t)row * w, (size_t)w * sizeof(uint16_t));
        }
        sync_y_start = y1;
        sync_y_end = y2 + 1;
    }

    // Sync cache to memory for DMA
    if (sync_y_end > sync_y_start) {
        uint16_t* row_start = s_dpi_fb + (size_t)sync_y_start * SCREEN_WIDTH;
        size_t row_bytes = (size_t)(sync_y_end - sync_y_start) * SCREEN_WIDTH * sizeof(uint16_t);
        syncRangeC2M(row_start, row_bytes);
    }

    Reliability::noteFrame();
    diagNoteFlush((uint32_t)w * (uint32_t)h, micros() - t0);
    lv_display_flush_ready(disp);
}

// P4-specific backlight control
void DisplayDriver::setBacklight(uint8_t brightness_percent) {
    if (brightness_percent > 100) {
        brightness_percent = 100;
    }
    backlight_percent = brightness_percent;
    if (initBacklightLedc() != ESP_OK) {
        return;
    }

    uint32_t duty = (1023U * brightness_percent) / 100U;
    ledc_set_duty(LEDC_LOW_SPEED_MODE, BL_LEDC_CH, duty);
    ledc_update_duty(LEDC_LOW_SPEED_MODE, BL_LEDC_CH);
    Serial.printf("Backlight set to: %d%% (duty=%lu)\n", brightness_percent, (unsigned long)duty);
}

void DisplayDriver::setBacklightOn() {
    setBacklight(100);
}

void DisplayDriver::setBacklightOff() {
    setBacklight(0);
}

void DisplayDriver::powerDown() {
    Serial.println("DisplayDriver: Powering down display for deep sleep...");
    setBacklightOff();
}

void DisplayDriver::setRotation(uint8_t rotation) {
    if (rotation != 0 && rotation != 2) {
        Serial.printf("Invalid rotation %d, must be 0 or 2\n", rotation);
        return;
    }
    current_rotation = rotation;
    if (disp) {
        lv_obj_invalidate(lv_screen_active());
    }
    Serial.printf("Display rotation set to %d degrees\n", rotation * 90);
}

uint8_t DisplayDriver::getRotation() const {
    return current_rotation;
}

#endif // HARDWARE_P4_7 || HARDWARE_P4_101

