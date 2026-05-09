#include "fyrtur_cover.h"
#include "esphome/core/log.h"
#include "esphome/core/preferences.h"

namespace esphome {
namespace fyrtur {

static const char *const TAG = "fyrtur";

// ── Packet sizes (header 3 bytes + payload + checksum 1 byte) ─────────────────
uint8_t FyrturCover::packet_size_(uint8_t type) {
  switch (type) {
    case 0xd0: return 10;  // version/config response (custom firmware only)
    case 0xd8: return 8;   // basic status
    case 0xda: return 11;  // extended status
    case 0xdb: return 9;   // limit status
    case 0xba: return 8;   // ping response
    default:   return 0;
  }
}

// ── TX ────────────────────────────────────────────────────────────────────────

void FyrturCover::send_frame_(uint8_t cmd1, uint8_t cmd2) {
  uint8_t frame[6] = {0x00, 0xff, 0x9a, cmd1, cmd2, uint8_t(cmd1 ^ cmd2)};
  write_array(frame, sizeof(frame));
  ESP_LOGD(TAG, "TX %02x %02x", cmd1, cmd2);
}

void FyrturCover::send_set_location_(uint32_t ticks) {
  // SET_LOCATION encodes (ticks >> 1) as a 12-bit value, motor shifts left by 1 on receipt.
  uint16_t v = uint16_t(ticks >> 1);
  if (v > 0x0FFF) v = 0x0FFF;
  send_frame_(0x50 | uint8_t(v >> 8), uint8_t(v));
}

void FyrturCover::start_ping_(Pending after) {
  pending_ = after;
  ping_retries_ = 0;
  send_frame_(0xa0, 0x01);
  state_ = State::PING_WAIT;
  state_deadline_ = millis() + 500;
}

void FyrturCover::execute_pending_() {
  ping_retries_ = 0;
  uint32_t now = millis();

  switch (pending_) {
    case Pending::OPEN:
      send_frame_(0x10, 0x00);  // GO_TO_POSITION(0) — motor 0% = fully open, no stall
      state_ = State::MOVING;
      current_operation = cover::COVER_OPERATION_OPENING;
      state_deadline_ = now + 90000;
      last_poll_ = now;
      if (position_known_) publish_state();
      break;

    case Pending::CLOSE:
      send_frame_(0x0a, 0xee);
      state_ = State::MOVING;
      current_operation = cover::COVER_OPERATION_CLOSING;
      state_deadline_ = now + 90000;
      last_poll_ = now;
      if (position_known_) publish_state();
      break;

    case Pending::POSITION: {
      float motor_pct = (1.0f - pending_pos_) * 100.0f;
      auto pos12 = uint16_t(motor_pct * 16.0f);
      if (pos12 > 1600) pos12 = 1600;
      send_frame_(0x10 | uint8_t(pos12 >> 8), uint8_t(pos12));
      state_ = State::MOVING;
      current_operation = (pending_pos_ > position) ? cover::COVER_OPERATION_OPENING
                                                     : cover::COVER_OPERATION_CLOSING;
      state_deadline_ = now + 90000;
      last_poll_ = now;
      if (position_known_) publish_state();
      break;
    }

    case Pending::STOP:
      send_frame_(0x0a, 0xcc);
      // Stay in MOVING briefly so the next poll captures the final resting position.
      state_ = State::MOVING;
      current_operation = cover::COVER_OPERATION_IDLE;
      state_deadline_ = now + 3000;
      last_poll_ = now;
      if (position_known_) publish_state();
      break;

    case Pending::LIMIT_STATUS:
      send_frame_(0xcc, 0xdf);
      state_ = State::IDLE;  // wait for 0xdb in on_packet_
      break;

    case Pending::CALIBRATE:
      send_frame_(0x0a, 0xdd);  // CMD_UP — stalls at hard stop
      state_ = State::CAL_WAIT_UP;
      state_deadline_ = now + 90000;
      last_poll_ = now;
      current_operation = cover::COVER_OPERATION_OPENING;
      if (position_known_) publish_state();
      break;

    case Pending::RESET_MAX_LENGTH:
      send_frame_(0xfa, 0x00);  // CMD_RESET_CURTAIN_LENGTH — restores factory limit, then stalls at top
      state_ = State::CAL_WAIT_UP;
      state_deadline_ = now + 90000;
      last_poll_ = now;
      current_operation = cover::COVER_OPERATION_OPENING;
      if (position_known_) publish_state();
      break;

    case Pending::NONE:
      state_ = State::IDLE;
      break;
  }
  pending_ = Pending::NONE;
}

// ── Setup / loop ──────────────────────────────────────────────────────────────

void FyrturCover::setup() {
  pref_ = global_preferences->make_preference<SavedState>(this->get_object_id_hash());
  SavedState saved{};
  if (pref_.load(&saved)) {
    needs_calibration_ = !saved.calibrated;
    if (saved.calibrated) {
      position = 1.0f - (saved.position_pct / 100.0f);
      position_known_ = true;
    }
  }

  if (calibration_needed_ != nullptr)
    calibration_needed_->publish_state(needs_calibration_);

  start_ping_(Pending::LIMIT_STATUS);
}

void FyrturCover::loop() {
  rx_process_bytes_();

  uint32_t now = millis();

  switch (state_) {
    case State::PING_WAIT:
      if (now > state_deadline_) {
        if (++ping_retries_ < 3) {
          send_frame_(0xa0, 0x01);
          state_deadline_ = now + 500;
        } else {
          ESP_LOGW(TAG, "Motor not responding to ping");
          state_ = State::IDLE;
          pending_ = Pending::NONE;
        }
      }
      break;

    case State::MOVING:
      if (now - last_poll_ >= 500) {
        last_poll_ = now;
        send_frame_(0xcc, 0xde);
      }
      if (now > state_deadline_) {
        ESP_LOGW(TAG, "Movement timeout — assuming stopped");
        state_ = State::IDLE;
        current_operation = cover::COVER_OPERATION_IDLE;
        if (position_known_) publish_state();
      }
      break;

    case State::CAL_WAIT_UP:
    case State::CAL_WAIT_DOWN:
      if (now - last_poll_ >= 500) {
        last_poll_ = now;
        send_frame_(0xcc, 0xde);
      }
      if (now > state_deadline_) {
        ESP_LOGW(TAG, "Calibration timeout");
        state_ = State::IDLE;
        current_operation = cover::COVER_OPERATION_IDLE;
        if (position_known_) publish_state();
      }
      break;

    case State::IDLE:
      break;
  }
}

// ── HA cover interface ────────────────────────────────────────────────────────

cover::CoverTraits FyrturCover::get_traits() {
  auto t = cover::CoverTraits();
  t.set_supports_position(true);
  t.set_supports_stop(true);
  t.set_is_assumed_state(false);
  return t;
}

void FyrturCover::control(const cover::CoverCall &call) {
  if (needs_calibration_) {
    ESP_LOGW(TAG, "Ignoring command — calibration needed");
    return;
  }

  if (call.get_stop()) {
    if (state_ == State::MOVING) {
      send_frame_(0x0a, 0xcc);
      state_deadline_ = millis() + 3000;
      current_operation = cover::COVER_OPERATION_IDLE;
      if (position_known_) publish_state();
    } else if (state_ == State::PING_WAIT) {
      pending_ = Pending::STOP;
    } else {
      start_ping_(Pending::STOP);
    }
    return;
  }

  if (!call.get_position().has_value()) return;

  float target = *call.get_position();
  Pending cmd;
  if (target >= 0.99f) {
    cmd = Pending::OPEN;
  } else if (target <= 0.01f) {
    cmd = Pending::CLOSE;
  } else {
    cmd = Pending::POSITION;
    pending_pos_ = target;
  }

  if (state_ == State::MOVING) {
    pending_ = cmd;
    execute_pending_();
  } else if (state_ == State::PING_WAIT) {
    pending_ = cmd;  // update what to run after the in-flight ping
  } else {
    start_ping_(cmd);
  }
}

void FyrturCover::dump_config() { LOG_COVER("", "Fyrtur", this); }

void FyrturCover::calibrate() {
  if (state_ == State::CAL_WAIT_UP || state_ == State::CAL_WAIT_DOWN) return;
  if (state_ == State::PING_WAIT) {
    pending_ = Pending::CALIBRATE;
  } else {
    start_ping_(Pending::CALIBRATE);
  }
}

void FyrturCover::set_max_length() {
  send_frame_(0xfa, 0xee);
  position = 0.0f;
  position_known_ = true;
  SavedState to_save{100.0f, !needs_calibration_};
  pref_.save(&to_save);
  publish_state();
}

void FyrturCover::reset_max_length() {
  if (state_ == State::CAL_WAIT_UP || state_ == State::CAL_WAIT_DOWN) return;
  if (state_ == State::PING_WAIT) {
    pending_ = Pending::RESET_MAX_LENGTH;
  } else {
    start_ping_(Pending::RESET_MAX_LENGTH);
  }
}

// ── RX ────────────────────────────────────────────────────────────────────────

void FyrturCover::rx_process_bytes_() {
  while (available()) {
    uint8_t b;
    read_byte(&b);

    if (rx_len_ == 0) {
      if (b != 0x00) continue;
    } else if (rx_len_ == 1) {
      if (b != 0xff) { rx_len_ = 0; continue; }
    }

    rx_buf_[rx_len_++] = b;

    if (rx_len_ == 3) {
      rx_expected_ = packet_size_(rx_buf_[2]);
      if (rx_expected_ == 0) {
        ESP_LOGD(TAG, "Unknown packet type 0x%02x — resyncing", rx_buf_[2]);
        rx_len_ = 0;
        continue;
      }
    }

    if (rx_len_ == rx_expected_) {
      uint8_t chk = 0;
      for (uint8_t i = 3; i < rx_len_ - 1; i++) chk ^= rx_buf_[i];
      if (chk == rx_buf_[rx_len_ - 1]) {
        on_packet_(rx_buf_[2], rx_buf_ + 3, rx_len_ - 4);
      } else {
        ESP_LOGW(TAG, "Checksum error on type 0x%02x", rx_buf_[2]);
      }
      rx_len_ = 0;
    }
  }
}

void FyrturMinVoltageNumber::control(float value) {
  parent_->write_min_voltage(value);
  publish_state(value);
}

void FyrturCover::write_min_voltage(float v) {
  // Voltage is encoded as uint8_t(volts * 16); resolution 0.0625 V.
  send_frame_(0x40, uint8_t(v * 16.0f));
  ESP_LOGD(TAG, "Writing min voltage: %.4f V", v);
}

void FyrturCover::on_packet_(uint8_t type, const uint8_t *data, uint8_t len) {
  if (type == 0xd0 && len >= 3 && min_voltage_number_ != nullptr) {
    // data[2] = stored minimum voltage, encoded as uint8_t(volts * 16).
    float voltage = data[2] / 16.0f;
    ESP_LOGD(TAG, "Motor min voltage: %.4f V (raw %u)", voltage, data[2]);
    min_voltage_number_->publish_state(voltage);
    return;
  }

  if (type == 0xba) {
    ESP_LOGD(TAG, "Pong — motor awake");
    if (state_ == State::PING_WAIT) execute_pending_();
    return;
  }

  if (type == 0xdb && len >= 5) {
    // data[1..2] = max_curtain_length (big-endian, ticks)
    max_curtain_length_ = (uint32_t(data[1]) << 8) | data[2];
    ESP_LOGD(TAG, "Limit status: max_length=%u ticks", max_curtain_length_);

    if (max_curtain_length_ > 0 && !needs_calibration_) {
      // Restore saved position without moving.
      SavedState saved{};
      if (pref_.load(&saved) && saved.calibrated) {
        uint32_t ticks = uint32_t(saved.position_pct * max_curtain_length_ / 100.0f);
        ESP_LOGD(TAG, "Restoring position %.1f%% (%u ticks)", saved.position_pct, ticks);
        send_set_location_(ticks);
      }
    }
    // Follow up with a normal status query to get current position.
    send_frame_(0xcc, 0xde);
    // On custom firmware, also request the version packet to read the stored min voltage.
    if (min_voltage_number_ != nullptr)
      send_frame_(0xcc, 0xdc);
    return;
  }

  if (type == 0xda && len >= 7 && (state_ == State::CAL_WAIT_UP || state_ == State::CAL_WAIT_DOWN)) {
    uint8_t motor_status = data[0];
    bool motor_active = (motor_status == 1 || motor_status == 2 ||
                         motor_status == 3 || motor_status == 5);
    if (!motor_active) {
      if (state_ == State::CAL_WAIT_UP) {
        ESP_LOGD(TAG, "Calibration: stalled at top, moving down 17°");
        send_frame_(0x0a, 0x0e);  // CMD_DOWN_17
        state_ = State::CAL_WAIT_DOWN;
        uint32_t now = millis();
        state_deadline_ = now + 10000;
        last_poll_ = now;
      } else {
        ESP_LOGI(TAG, "Calibration complete — setting position 0");
        send_set_location_(0);
        position = 1.0f;
        position_known_ = true;
        needs_calibration_ = false;
        if (calibration_needed_ != nullptr)
          calibration_needed_->publish_state(false);
        SavedState to_save{0.0f, true};
        pref_.save(&to_save);
        state_ = State::IDLE;
        current_operation = cover::COVER_OPERATION_IDLE;
        publish_state();
      }
    }
    return;
  }

  if (type == 0xda && len >= 7) {
    uint8_t motor_status = data[0];
    // data[3] = position integer part (0–100), data[4] = fractional (out of 256)
    float motor_pct = data[3] + data[4] / 256.0f;
    // Motor: 0 % = open/top, 100 % = closed/bottom
    // ESPHome: 1.0 = open, 0.0 = closed
    float pos = 1.0f - (motor_pct / 100.0f);
    if (pos < 0.0f) pos = 0.0f;
    if (pos > 1.0f) pos = 1.0f;

    position = pos;
    position_known_ = true;

    ESP_LOGD(TAG, "Motor status=%u pos=%.1f%%", motor_status, motor_pct);

    bool motor_active = (motor_status == 1 || motor_status == 2 ||
                         motor_status == 3 || motor_status == 5);

    if (state_ == State::MOVING) {
      // 0 = Stopped, 6 = Error.  All other values (Moving, Stopping,
      // Calibrating, Stalled) mean keep waiting.
      if (!motor_active) {
        state_ = State::IDLE;
        current_operation = cover::COVER_OPERATION_IDLE;

        if (motor_status == 0 && saw_calibrating_) {
          saw_calibrating_ = false;
          needs_calibration_ = false;
          if (calibration_needed_ != nullptr)
            calibration_needed_->publish_state(false);
        }

        // Save position and calibration state to flash on every stop.
        SavedState to_save{motor_pct, !needs_calibration_};
        pref_.save(&to_save);

      } else if (motor_status == 3) {
        saw_calibrating_ = true;
      }
    } else if (state_ == State::IDLE && motor_active) {
      // Motor is active (e.g. auto-calibrating on boot) but we stopped polling.
      // Re-enter MOVING so we keep polling until it settles.
      state_ = State::MOVING;
      current_operation = cover::COVER_OPERATION_OPENING;
      uint32_t now = millis();
      state_deadline_ = now + 90000;
      last_poll_ = now;
    }
    publish_state();
  }
}

}  // namespace fyrtur
}  // namespace esphome
