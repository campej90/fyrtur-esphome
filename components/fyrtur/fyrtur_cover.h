#pragma once

#include "esphome/core/component.h"
#include "esphome/core/preferences.h"
#include "esphome/components/binary_sensor/binary_sensor.h"
#include "esphome/components/cover/cover.h"
#include "esphome/components/number/number.h"
#include "esphome/components/uart/uart.h"

namespace esphome {
namespace fyrtur {

class FyrturCover;

// Number entity for configuring the motor's minimum operating voltage.
// Only functional with the mjuhanne custom motor firmware.
class FyrturMinVoltageNumber : public number::Number {
 public:
  void set_parent(FyrturCover *parent) { parent_ = parent; }

 protected:
  void control(float value) override;

 private:
  FyrturCover *parent_{nullptr};
};

class FyrturCover : public cover::Cover, public Component, public uart::UARTDevice {
 public:
  void setup() override;
  void loop() override;
  void dump_config() override;
  cover::CoverTraits get_traits() override;
  void set_calibration_needed_sensor(binary_sensor::BinarySensor *s) { calibration_needed_ = s; }
  void set_min_voltage_number(FyrturMinVoltageNumber *n) { min_voltage_number_ = n; }
  void calibrate();
  void set_max_length();
  void reset_max_length();
  void write_min_voltage(float v);

 protected:
  void control(const cover::CoverCall &call) override;

 private:
  enum class State : uint8_t { IDLE, PING_WAIT, MOVING, CAL_WAIT_UP, CAL_WAIT_DOWN };
  enum class Pending : uint8_t { NONE, LIMIT_STATUS, OPEN, CLOSE, STOP, POSITION, CALIBRATE, RESET_MAX_LENGTH };

  struct SavedState {
    float position_pct;  // motor convention: 0 = open, 100 = closed
    bool calibrated;
  };
  void send_frame_(uint8_t cmd1, uint8_t cmd2);
  void send_set_location_(uint32_t ticks);
  void start_ping_(Pending after);
  void execute_pending_();
  void rx_process_bytes_();
  void on_packet_(uint8_t type, const uint8_t *data, uint8_t len);
  static uint8_t packet_size_(uint8_t type);

  binary_sensor::BinarySensor *calibration_needed_{nullptr};
  FyrturMinVoltageNumber *min_voltage_number_{nullptr};

  State state_{State::IDLE};
  Pending pending_{Pending::NONE};
  float pending_pos_{0.0f};
  bool position_known_{false};
  bool saw_calibrating_{false};
  bool needs_calibration_{true};
  uint32_t max_curtain_length_{0};
  ESPPreferenceObject pref_;

  uint32_t state_deadline_{0};
  uint32_t last_poll_{0};
  uint8_t ping_retries_{0};

  uint8_t rx_buf_[12]{};
  uint8_t rx_len_{0};
  uint8_t rx_expected_{0};
};

}  // namespace fyrtur
}  // namespace esphome
