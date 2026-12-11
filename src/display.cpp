#include "display.h"

#include <algorithm>
#include <cmath>
#include <cstring>

#include <esp_heap_caps.h>

#include "ui/StatusIcons.h"
#include "ui/UiTheme.h"

namespace {
namespace status_icons = rvf::status_icons;

const uint8_t* connectionBitmap(rvf::ConnectionIcon icon) {
    switch (icon) {
        case rvf::ConnectionIcon::Search: return status_icons::kSearch;
        case rvf::ConnectionIcon::Bluetooth: return status_icons::kBluetooth;
        case rvf::ConnectionIcon::Camera: return status_icons::kCamera;
        case rvf::ConnectionIcon::Wifi: return status_icons::kWifi;
        case rvf::ConnectionIcon::Monitor: return status_icons::kMonitor;
    }
    return status_icons::kSearch;
}

const char* safeText(const char* value, const char* fallback = "") {
    return value != nullptr && value[0] != '\0' ? value : fallback;
}

uint16_t gray565(float intensity) {
    const uint8_t five = static_cast<uint8_t>(rvf::uiClamp01(intensity) * 31.0f + 0.5f);
    const uint8_t six = static_cast<uint8_t>(rvf::uiClamp01(intensity) * 63.0f + 0.5f);
    return static_cast<uint16_t>((five << 11) | (six << 5) | five);
}

}  // namespace

bool DisplayUi::begin() {
    auto cfg = M5.config();
    cfg.serial_baudrate = 115200;
    cfg.output_power = false;
    cfg.internal_imu = true;
    cfg.internal_mic = false;
    cfg.internal_rtc = false;
    cfg.internal_spk = rvf::UiTheme::kSoundEnabled;
    M5.begin(cfg);

    _canvas.setColorDepth(16);
    _canvasUsePsram = psramFound();
    _canvas.setPsram(_canvasUsePsram);
    Serial.printf("UI Canvas: storage=%s free_int=%lu largest_int=%lu free_psram=%lu largest_psram=%lu\n",
                  _canvasUsePsram ? "psram" : "internal",
                  static_cast<unsigned long>(heap_caps_get_free_size(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT)),
                  static_cast<unsigned long>(heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT)),
                  static_cast<unsigned long>(heap_caps_get_free_size(MALLOC_CAP_SPIRAM)),
                  static_cast<unsigned long>(heap_caps_get_largest_free_block(MALLOC_CAP_SPIRAM)));
    const uint8_t brightness = rvf::UiTheme::kBrightnessLevels[_brightnessLevel];
    _backlight.begin(brightness);
    M5.Display.setBrightness(brightness);
    if (!createCanvasFor(rvf::UiOrientation::Landscape)) return false;
    clear(rvf::UiTheme::kBlack);
    pushCanvas();
    return true;
}

bool DisplayUi::createCanvasFor(rvf::UiOrientation orientation) {
    const uint8_t primaryRotation = orientation == rvf::UiOrientation::Portrait ? 0 : 1;
    const uint8_t alternateRotation = orientation == rvf::UiOrientation::Portrait ? 2 : 3;
    M5.Display.setRotation(primaryRotation);
    bool shapeMatches = orientation == rvf::UiOrientation::Portrait
                            ? M5.Display.width() < M5.Display.height()
                            : M5.Display.width() > M5.Display.height();
    if (!shapeMatches) M5.Display.setRotation(alternateRotation);

    const int16_t width = M5.Display.width();
    const int16_t height = M5.Display.height();
    // Keep the always-on portrait UI in PSRAM, but use DMA-capable internal RAM
    // for the short-lived landscape preview canvas. A full 240x135 RGB565 frame
    // is 64.8 KiB and fits after Wi-Fi/BLE bring-up on StickS3.
    _canvasUsePsram = orientation != rvf::UiOrientation::Landscape && psramFound();
    _canvas.setPsram(_canvasUsePsram);
    void* sprite = _canvas.createSprite(width, height);
    if (sprite == nullptr && !_canvasUsePsram && psramFound()) {
        Serial.println("UI Canvas: internal allocation failed; retrying in PSRAM");
        _canvasUsePsram = true;
        _canvas.setPsram(true);
        sprite = _canvas.createSprite(width, height);
    }
    if (sprite == nullptr) return false;

    _width = width;
    _height = height;
    _orientation = orientation;
    _canvasReady = true;
    _canvas.setTextSize(1);
    _canvas.setTextWrap(false);
    _sceneDrawn = false;
    return true;
}

bool DisplayUi::setOrientation(rvf::UiOrientation orientation) {
    if (_canvasReady && orientation == _orientation) return true;
    if (_frameWriteActive) return false;

    const uint32_t nowMs = millis();
    if (_canvasReady && _orientationFailurePending && orientation == _failedOrientation &&
        static_cast<int32_t>(nowMs - _orientationRetryAfterMs) < 0) {
        return false;
    }

    const rvf::UiOrientation previous = _orientation;
    const bool hadCanvas = _canvasReady;
    Serial.printf("UI Canvas: switch %s -> %s heap=%lu psram=%lu\n",
                  previous == rvf::UiOrientation::Portrait ? "portrait" : "landscape",
                  orientation == rvf::UiOrientation::Portrait ? "portrait" : "landscape",
                  static_cast<unsigned long>(ESP.getFreeHeap()),
                  static_cast<unsigned long>(heap_caps_get_free_size(MALLOC_CAP_SPIRAM)));

    if (_canvasReady) {
        _canvas.deleteSprite();
        _canvasReady = false;
    }
    if (!createCanvasFor(orientation)) {
        _failedOrientation = orientation;
        _orientationRetryAfterMs = nowMs + rvf::UiTheme::kCanvasAllocationRetryMs;
        _orientationFailurePending = true;
        Serial.printf("UI Canvas: create failed; restoring previous orientation; retry_in=%lums "
                      "largest_int=%lu largest_psram=%lu\n",
                      static_cast<unsigned long>(rvf::UiTheme::kCanvasAllocationRetryMs),
                      static_cast<unsigned long>(heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT)),
                      static_cast<unsigned long>(heap_caps_get_largest_free_block(MALLOC_CAP_SPIRAM)));
        _canvas.deleteSprite();
        _canvasReady = false;
        if (hadCanvas && createCanvasFor(previous)) {
            clear(rvf::UiTheme::kBlack);
            pushCanvas();
        }
        return false;
    }

    _orientationFailurePending = false;
    clear(rvf::UiTheme::kBlack);
    pushCanvas();
    Serial.printf("UI Canvas: ready %dx%d storage=%s heap=%lu psram=%lu\n",
                  _width,
                  _height,
                  _canvasUsePsram ? "psram" : "internal",
                  static_cast<unsigned long>(ESP.getFreeHeap()),
                  static_cast<unsigned long>(heap_caps_get_free_size(MALLOC_CAP_SPIRAM)));
    return true;
}

void DisplayUi::pushCanvas() {
    if (_canvasReady) _canvas.pushSprite(&M5.Display, 0, 0);
}

void DisplayUi::setMirrored(bool mirrored) {
    _mirrored = mirrored;
}

bool DisplayUi::toggleMirror() {
    _mirrored = !_mirrored;
    return _mirrored;
}

void DisplayUi::setBrightnessLevel(uint8_t level) {
    _brightnessLevel = level < rvf::UiTheme::kBrightnessLevels.size()
                           ? level
                           : rvf::UiTheme::kDefaultBrightnessLevel;
}

uint8_t DisplayUi::cycleBrightnessLevel() {
    _brightnessLevel = (_brightnessLevel + 1) % rvf::UiTheme::kBrightnessLevels.size();
    return _brightnessLevel;
}

void DisplayUi::clear(uint16_t color) {
    if (_canvasReady) _canvas.fillScreen(color);
}

uint32_t DisplayUi::renderIntervalMs(rvf::UiScene scene) const {
    if (scene == rvf::UiScene::CameraSleep) return 1000U / rvf::UiTheme::kSleepAnimationFps;
    if (scene == rvf::UiScene::WifiProvisioning) return 500U;
    if (scene == rvf::UiScene::Error) return 1000U;
    return 1000U / rvf::UiTheme::kRemoteAnimationFps;
}

void DisplayUi::updateBacklight(const rvf::UiViewModel& view) {
    const bool sleeping = view.scene == rvf::UiScene::CameraSleep;
    const uint8_t brightness = rvf::UiTheme::kBrightnessLevels[_brightnessLevel];
    const uint8_t sleepBrightness = brightness * rvf::UiTheme::kSleepBrightness /
        rvf::UiTheme::kBrightnessLevels[rvf::UiTheme::kDefaultBrightnessLevel];
    _backlight.setTarget(sleeping ? sleepBrightness : brightness,
                         sleeping ? rvf::UiTheme::kSleepDimDurationMs
                                  : rvf::UiTheme::kWakeBrightenDurationMs,
                         view.nowMs);
    if (_backlight.update(view.nowMs)) M5.Display.setBrightness(_backlight.value());
}

void DisplayUi::render(const rvf::UiViewModel& view) {
    if (!setOrientation(view.orientation) || !_canvasReady) return;
    updateBacklight(view);

    const bool sceneChanged = !_sceneDrawn || view.scene != _lastScene;
    if (view.scene == rvf::UiScene::LivePreview) {
        _lastScene = view.scene;
        _sceneDrawn = true;
        return;
    }
    if (!sceneChanged && rvf::uiElapsedMs(view.nowMs, _lastRenderAtMs) < renderIntervalMs(view.scene)) {
        return;
    }

    _lastRenderAtMs = view.nowMs;
    _lastScene = view.scene;
    _sceneDrawn = true;
    clear(rvf::UiTheme::kBlack);
    switch (view.scene) {
        case rvf::UiScene::Boot:
            drawBoot(view);
            break;
        case rvf::UiScene::PairingGuide:
            drawPairingGuide(view);
            break;
        case rvf::UiScene::WifiProvisioning:
            drawWifiProvisioning(view);
            break;
        case rvf::UiScene::Pairing:
        case rvf::UiScene::Connecting:
            drawConnecting(view);
            break;
        case rvf::UiScene::RemoteReady:
            drawRemote(view);
            break;
        case rvf::UiScene::ResetPairing:
            drawReset(view);
            break;
        case rvf::UiScene::CameraSleep:
            drawSleep(view);
            break;
        case rvf::UiScene::Disconnected:
            drawDisconnected(view);
            break;
        case rvf::UiScene::Error:
            drawError(view);
            break;
        case rvf::UiScene::LivePreview:
            break;
    }
    if (view.scene != rvf::UiScene::LivePreview) drawShutterOverlay(view);
    pushCanvas();
}

LovyanGFX* DisplayUi::beginLiveFrame() {
    if (!_canvasReady || _frameWriteActive || _orientation != rvf::UiOrientation::Landscape) return nullptr;
    _frameWriteActive = true;
    return &_canvas;
}

void DisplayUi::finishLiveFrame(bool push) {
    if (!_frameWriteActive) return;
    if (push) pushCanvas();
    _frameWriteActive = false;
}

void DisplayUi::renderLiveFrameOverlay(const rvf::UiViewModel& view,
                                      bool showLevelGuide,
                                      const rvf::LevelAngles& levelAngles,
                                      bool showFocusTarget,
                                      bool focusConfirmed) {
    if (!_canvasReady || !_frameWriteActive) return;
    if (showLevelGuide) drawLevelGuide(levelAngles);
    if (showFocusTarget) drawFocusTarget(focusConfirmed);
    drawBatteryIndicator(view);
    drawShutterOverlay(view);
}

void DisplayUi::drawFocusTarget(bool confirmed) {
    constexpr int16_t kHalfWidth = 9;
    constexpr int16_t kHalfHeight = 7;
    constexpr int16_t kCornerLength = 5;
    constexpr int16_t kTileSize = kCornerLength + 2;
    const lgfx::argb8888_t stroke = confirmed ? lgfx::argb8888_t(255, 0, 255, 0)
                                              : lgfx::argb8888_t(153, 255, 255, 0);
    const lgfx::argb8888_t outline(confirmed ? 255 : 72, 0, 0, 0);
    const int16_t left = _width / 2 - kHalfWidth;
    const int16_t right = _width / 2 + kHalfWidth;
    const int16_t top = _height / 2 - kHalfHeight;
    const int16_t bottom = _height / 2 + kHalfHeight;
    const int16_t rightStart = right - kCornerLength + 1;
    const int16_t bottomStart = bottom - kCornerLength + 1;

    // Mirror one corner shape and alpha-blend it onto the decoded frame.
    const auto drawCorner = [this, stroke, outline](int16_t x, int16_t y,
                                                     bool flipX, bool flipY) {
        lgfx::argb8888_t pixels[kTileSize * kTileSize];
        for (int16_t row = 0; row < kTileSize; ++row) {
            const int16_t v = flipY ? kTileSize - 1 - row : row;
            for (int16_t col = 0; col < kTileSize; ++col) {
                const int16_t u = flipX ? kTileSize - 1 - col : col;
                const bool onStroke = (v == 1 && u >= 1 && u <= kCornerLength) ||
                                      (u == 1 && v >= 1 && v <= kCornerLength);
                if (onStroke) {
                    pixels[row * kTileSize + col] = stroke;
                } else if (u < 3 || v < 3) {
                    pixels[row * kTileSize + col] = outline;
                }
            }
        }
        _canvas.pushAlphaImage(x - 1, y - 1, kTileSize, kTileSize, pixels);
    };
    drawCorner(left, top, false, false);
    drawCorner(rightStart, top, true, false);
    drawCorner(left, bottomStart, false, true);
    drawCorner(rightStart, bottomStart, true, true);
}

void DisplayUi::drawLevelGuide(const rvf::LevelAngles& angles) {
    constexpr float kMaxDisplayedAngle = 0.44f;
    constexpr float kLevelTolerance = 0.01745f;
    constexpr int16_t kHalfLength = 28;
    constexpr int16_t kMaxPitchOffset = 10;
    const int16_t centerX = _width / 2;
    const int16_t referenceY = _height * 4 / 5;
    const float roll = std::max(-kMaxDisplayedAngle, std::min(kMaxDisplayedAngle, angles.roll));
    const float pitch = std::max(-kMaxDisplayedAngle, std::min(kMaxDisplayedAngle, angles.pitch));
    const int16_t centerY = referenceY - std::lround(pitch * kMaxPitchOffset / kMaxDisplayedAngle);
    const int16_t dx = static_cast<int16_t>(std::lround(kHalfLength * std::cos(roll)));
    const int16_t dy = static_cast<int16_t>(std::lround(kHalfLength * std::sin(_mirrored ? -roll : roll)));
    const bool level = std::fabs(angles.roll) <= kLevelTolerance &&
                       std::fabs(angles.pitch) <= kLevelTolerance;
    const uint16_t color = level ? 0x7DF0 : 0xC618;
    _canvas.drawFastHLine(centerX - kHalfLength - 7, referenceY, 3, 0x8410);
    _canvas.drawFastHLine(centerX + kHalfLength + 5, referenceY, 3, 0x8410);
    _canvas.drawLine(centerX - dx, centerY - dy + 1, centerX + dx, centerY + dy + 1,
                     rvf::UiTheme::kBlack);
    _canvas.drawLine(centerX - dx, centerY - dy, centerX + dx, centerY + dy, color);
}

void DisplayUi::drawBoot(const rvf::UiViewModel& view) {
    const int16_t centerY = _height / 2;
    drawStatusIcon(status_icons::kCamera, centerY, gray565(0.65f + 0.35f * view.sceneProgress));
    drawCenteredText(safeText(view.connectionStatus, "Starting..."), centerY + 36, rvf::UiTheme::kWhite);
}

void DisplayUi::drawPairingGuide(const rvf::UiViewModel& view) {
    drawCenteredText("PAIR CAMERA", 19, rvf::UiTheme::kWhite);
    constexpr int16_t optionWidth = 62;
    constexpr int16_t optionHeight = 30;
    constexpr int16_t gap = 8;
    constexpr int16_t top = 43;
    const int16_t left = (_width - 3 * optionWidth - 2 * gap) / 2;
    const bool gr2Selected = view.pairingGuideGr2Selected;
    const bool gr4Selected = view.pairingGuideGr4Selected;

    const auto drawOption = [this, left](const char* label, int16_t index, bool selected) {
        const int16_t x = left + index * (optionWidth + gap);
        const uint16_t color = selected ? rvf::UiTheme::kGreen : rvf::UiTheme::kDarkGray;
        _canvas.drawRect(x, top, optionWidth, optionHeight, color);
        if (selected) {
            _canvas.drawRect(x + 1, top + 1, optionWidth - 2, optionHeight - 2, color);
        }
        _canvas.setTextSize(1);
        _canvas.setTextColor(selected ? rvf::UiTheme::kGreen : rvf::UiTheme::kWhite,
                             rvf::UiTheme::kBlack);
        _canvas.setCursor(x + (optionWidth - _canvas.textWidth(label)) / 2, top + 11);
        _canvas.print(label);
    };

    drawOption("GR II", 0, gr2Selected);
    drawOption("GR III", 1, !gr2Selected && !gr4Selected);
    drawOption("GR IV", 2, gr4Selected);
    drawCenteredText("A: CONFIRM    B: SELECT", 89, rvf::UiTheme::kWhite);
    drawCenteredText(gr2Selected ? "Enable camera WiFi first" : "Power on camera first",
                     107,
                     rvf::UiTheme::kGray);
}

void DisplayUi::drawWifiProvisioning(const rvf::UiViewModel& view) {
    drawCenteredText("GR II WIFI SETUP", 14, rvf::UiTheme::kWhite);
    if (view.wifiProvisioningPreparing) {
        drawCenteredText("SCANNING CAMERA WIFI", 54, rvf::UiTheme::kGreen);
        drawCenteredText("PLEASE WAIT...", 72, rvf::UiTheme::kGray);
        return;
    }
    drawCenteredText("1. PHONE JOIN", 32, rvf::UiTheme::kGray);
    drawCenteredText(safeText(view.provisioningSsid, "GR-II-Setup"), 45, rvf::UiTheme::kGreen);
    char passwordLine[40] = {0};
    snprintf(passwordLine, sizeof(passwordLine), "PASSWORD: %s",
             safeText(view.provisioningPassword, "SEE SCREEN"));
    drawCenteredText(passwordLine, 58, rvf::UiTheme::kGray);
    drawCenteredText("2. OPEN IN BROWSER", 77, rvf::UiTheme::kGray);
    drawCenteredText(safeText(view.provisioningUrl, "http://192.168.4.1"), 90,
                     rvf::UiTheme::kGreen);
    drawCenteredText("HOLD B: CANCEL", 111, rvf::UiTheme::kDarkGray);
}

void DisplayUi::drawConnecting(const rvf::UiViewModel& view) {
    const int16_t centerY = _height / 2;
    const uint16_t green = static_cast<uint16_t>(42.0f + 21.0f * view.sceneProgress) << 5;
    drawStatusIcon(connectionBitmap(view.connectionIcon), centerY, green);
    drawCenteredText(safeText(view.connectionStatus, "Connecting..."), centerY + 36, rvf::UiTheme::kWhite);
}

void DisplayUi::drawRemote(const rvf::UiViewModel& view) {
    const int16_t centerY = _height / 2;
    const uint16_t tint = view.focusActive ? rvf::UiTheme::kGreen : rvf::UiTheme::kWhite;
    drawStatusIcon(status_icons::kCamera, centerY - 7, tint);
    drawCenteredText("Remote shutter", centerY - 47, rvf::UiTheme::kWhite);
    drawCenteredText("A: Photo    B: Live view", centerY + 26, rvf::UiTheme::kWhite);
    if (view.wifiReadyForResume) {
        drawCenteredText("Wi-Fi ready", centerY + 43, rvf::UiTheme::kGreen);
    }
    drawBatteryIndicator(view);
}

void DisplayUi::drawReset(const rvf::UiViewModel& view) {
    const int16_t centerY = _height / 2;
    const uint16_t tint = view.resetSplitActive ? rvf::UiTheme::kRed : rvf::UiTheme::kGreen;
    drawStatusIcon(status_icons::kReset, centerY, tint);
    drawCenteredText("Reset pairing", centerY + 36, rvf::UiTheme::kWhite);

    const int16_t barWidth = _width * rvf::UiTheme::kResetProgressWidthPct / 100;
    const int16_t barX = (_width - barWidth) / 2;
    const int16_t barY = _height - rvf::UiTheme::kResetProgressBottom -
                         rvf::UiTheme::kResetProgressHeight;
    _canvas.fillRect(barX, barY, barWidth, rvf::UiTheme::kResetProgressHeight,
                     rvf::UiTheme::kDarkGray);
    _canvas.fillRect(barX,
                     barY,
                     static_cast<int16_t>(barWidth * rvf::uiClamp01(view.resetProgress)),
                     rvf::UiTheme::kResetProgressHeight,
                     rvf::UiTheme::kRed);
}

void DisplayUi::drawSleep(const rvf::UiViewModel& view) {
    const int16_t centerY = _height / 2;
    const int16_t drift = static_cast<int16_t>(10.0f * view.sleepProgress);
    drawStatusIcon(status_icons::kMoon, centerY - drift, rvf::UiTheme::kSleepGray);
    drawCenteredText("Camera not ready", centerY + 33, rvf::UiTheme::kWhite);
    drawCenteredText("A: Reconnect", centerY + 50, rvf::UiTheme::kGray);
}

void DisplayUi::drawDisconnected(const rvf::UiViewModel& view) {
    const int16_t centerY = _height / 2;
    drawStatusIcon(status_icons::kDisconnected, centerY, gray565(0.55f + 0.35f * view.sceneProgress));
    drawCenteredText("Disconnected", centerY + 36, rvf::UiTheme::kWhite);
}

void DisplayUi::drawStatusIcon(const uint8_t* bitmap, int16_t centerY, uint16_t color) {
    constexpr int16_t size = status_icons::kSize;
    _canvas.drawXBitmap((_width - size) / 2, centerY - size / 2, bitmap, size, size, color);
}

void DisplayUi::drawCenteredText(const char* text, int16_t y, uint16_t color) {
    char clipped[41];
    const size_t maxChars = _width < _height ? 20 : 36;
    snprintf(clipped, sizeof(clipped), "%.*s", static_cast<int>(maxChars), safeText(text));
    _canvas.setTextSize(1);
    _canvas.setTextColor(color, rvf::UiTheme::kBlack);
    const int16_t x = std::max<int16_t>(0, (_width - static_cast<int16_t>(strlen(clipped) * 6)) / 2);
    _canvas.setCursor(x, y);
    _canvas.print(clipped);
}

void DisplayUi::drawError(const rvf::UiViewModel& view) {
    drawStatusIcon(status_icons::kWarning, _height / 2 - 34, rvf::UiTheme::kRed);
    drawCenteredText(safeText(view.errorTitle, "Camera unavailable"), _height / 2, rvf::UiTheme::kWhite);
    drawCenteredText(safeText(view.errorDetail, "Press A to retry"), _height / 2 + 14, rvf::UiTheme::kGray);
}

void DisplayUi::drawBatteryIndicator(const rvf::UiViewModel& view) {
    const int percent = view.deviceBatteryPercent;
    const int16_t x = _width - 22;
    const int16_t y = 7;
    if (view.deviceCharging) {
        // Primitive lightning glyph avoids depending on Unicode font support.
        const int16_t boltX = x - 8;
        _canvas.drawLine(boltX + 5, y, boltX + 1, y + 4, rvf::UiTheme::kGreen);
        _canvas.drawLine(boltX + 1, y + 4, boltX + 4, y + 4, rvf::UiTheme::kGreen);
        _canvas.drawLine(boltX + 4, y + 4, boltX, y + 8, rvf::UiTheme::kGreen);
    }
    _canvas.drawRect(x, y, 14, 8, rvf::UiTheme::kWhite);
    _canvas.fillRect(x + 14, y + 2, 2, 4, rvf::UiTheme::kWhite);
    if (percent >= 0) {
        const int16_t fill = std::max<int16_t>(1, std::min<int16_t>(10, percent / 10));
        const uint16_t color = percent < 20 ? rvf::UiTheme::kRed : rvf::UiTheme::kWhite;
        _canvas.fillRect(x + 2, y + 2, fill, 4, color);
    }
}

void DisplayUi::drawShutterOverlay(const rvf::UiViewModel& view) {
    if (!view.shutterOverlayActive) return;
    if (view.scene != rvf::UiScene::LivePreview) {
        const float intensity = 1.0f - rvf::uiEaseOut(view.overlayProgress);
        _canvas.fillScreen(view.shutterFailed ?
                               static_cast<uint16_t>((static_cast<uint16_t>(31 * intensity) << 11)) :
                               gray565(intensity));
        return;
    }

    const float triangular = view.overlayProgress <= 0.5f
                                 ? view.overlayProgress * 2.0f
                                 : (1.0f - view.overlayProgress) * 2.0f;
    const int16_t thickness = std::max<int16_t>(1,
        static_cast<int16_t>(rvf::UiTheme::kShutterFrameWidth * rvf::uiEaseOut(triangular)));
    const uint16_t color = view.shutterFailed ? rvf::UiTheme::kRed : rvf::UiTheme::kWhite;
    _canvas.fillRect(0, 0, _width, thickness, color);
    _canvas.fillRect(0, _height - thickness, _width, thickness, color);
    _canvas.fillRect(0, 0, thickness, _height, color);
    _canvas.fillRect(_width - thickness, 0, thickness, _height, color);
}

void DisplayUi::showBoot(const char* message) {
    rvf::UiViewModel view;
    view.scene = rvf::UiScene::Boot;
    view.nowMs = millis();
    view.sceneProgress = 0.5f;
    view.connectionStatus = message;
    _sceneDrawn = false;
    render(view);
}

void DisplayUi::showStatus(const char*, const char*, const char*, const char*) {
    rvf::UiViewModel view;
    view.scene = rvf::UiScene::Pairing;
    view.nowMs = millis();
    view.sceneProgress = 0.25f;
    _sceneDrawn = false;
    render(view);
}

void DisplayUi::showStatus(const String& line1, const String& line2, const String& line3, const String& line4) {
    showStatus(line1.c_str(), line2.c_str(), line3.c_str(), line4.c_str());
}

void DisplayUi::showError(const char* message, const char* detail) {
    rvf::UiViewModel view;
    view.scene = rvf::UiScene::Error;
    view.nowMs = millis();
    view.errorTitle = message;
    view.errorDetail = detail;
    _sceneDrawn = false;
    render(view);
}

void DisplayUi::showError(const String& message, const String& detail) {
    showError(message.c_str(), detail.c_str());
}

void DisplayUi::showPasskeyEntry(const uint8_t digits[6], uint8_t activeIndex) {
    if (!setOrientation(rvf::UiOrientation::Landscape) || !_canvasReady) return;
    clear(rvf::UiTheme::kBlack);

    drawCenteredText("PAIRING PASSKEY", 17, rvf::UiTheme::kGreen);
    drawCenteredText("Match camera code", 34, rvf::UiTheme::kGray);

    const int16_t cellW = 16;
    const int16_t cellH = 30;
    const int16_t gap = 3;
    const int16_t totalW = 6 * cellW + 5 * gap;
    const int16_t startX = (_width - totalW) / 2;
    const int16_t y = _height / 2 - cellH / 2;

    _canvas.setTextSize(2);
    for (uint8_t i = 0; i < 6; ++i) {
        const int16_t x = startX + i * (cellW + gap);
        const bool active = i == activeIndex;
        const bool confirmed = i < activeIndex;
        const uint16_t frame = active ? rvf::UiTheme::kGreen : rvf::UiTheme::kDarkGray;
        const uint16_t text = active ? rvf::UiTheme::kGreen :
                              (confirmed ? rvf::UiTheme::kWhite : rvf::UiTheme::kGray);
        _canvas.drawRoundRect(x, y, cellW, cellH, 4, frame);
        _canvas.setTextColor(text, rvf::UiTheme::kBlack);
        _canvas.setCursor(x + 2, y + 7);
        _canvas.print(static_cast<char>('0' + (digits[i] % 10)));
    }

    _canvas.setTextSize(1);
    if (activeIndex >= 6) {
        drawCenteredText("Submitting...", _height - 28, rvf::UiTheme::kGreen);
    } else {
        drawCenteredText("A:+1  B:next", _height - 38, rvf::UiTheme::kWhite);
        drawCenteredText("Hold A:submit", _height - 24, rvf::UiTheme::kWhite);
    }
    pushCanvas();
}
