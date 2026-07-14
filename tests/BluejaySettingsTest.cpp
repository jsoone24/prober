#include "esctool/BluejaySettings.h"

#include <algorithm>
#include <cstdlib>
#include <iostream>
#include <string>
#include <vector>

using namespace esctool;

namespace {

void require(bool condition, const std::string& message) {
  if (!condition) {
    std::cerr << "FAIL: " << message << '\n';
    std::exit(1);
  }
}

std::vector<uint8_t> make_page(uint8_t layout_version = 208,
                               uint8_t pwm_khz = 48,
                               const std::string& target = "#A_H_30#") {
  std::vector<uint8_t> page(512, 0xFF);
  page[BJ::OFF_MAIN_REVISION] = 0;
  page[BJ::OFF_SUB_REVISION] = 21;
  page[BJ::OFF_LAYOUT_REVISION] = layout_version;
  page[BJ::OFF_PWM_FREQUENCY] = pwm_khz;
  std::fill_n(page.begin() + BJ::OFF_LAYOUT, BJ::SIZE_LAYOUT, (uint8_t)' ');
  std::copy(target.begin(), target.end(), page.begin() + BJ::OFF_LAYOUT);
  return page;
}

BluejayIdentity identity_for(const std::vector<uint8_t>& page) {
  BluejayRawEeprom raw{};
  std::copy_n(page.begin(), BJ::EEPROM_SIZE, raw.bytes.begin());
  BluejayIdentity id{};
  require(bj_parse_identity(raw, &id), "identity should parse");
  return id;
}

void test_identity_validation() {
  std::string reason;
  auto valid = identity_for(make_page());
  require(bj_validate_identity(valid, &reason), "Bluejay layout 208 should validate: " + reason);

  auto legacy_page = make_page(33, 0xFF);
  auto legacy = identity_for(legacy_page);
  require(!bj_validate_identity(legacy, &reason), "BLHeli_S layout 33 must not be reported as Bluejay");
  require(reason.find("layout 33") != std::string::npos, "legacy rejection should identify layout 33");

  auto malformed = identity_for(make_page(208, 48, "A_H_30"));
  require(!bj_validate_identity(malformed, &reason), "target without hash delimiters must be rejected");

  auto invalid_pwm = identity_for(make_page(208, 255));
  require(!bj_validate_identity(invalid_pwm, &reason), "PWM 255 must not be accepted as Bluejay identity");
}

void test_migration_rejects_legacy_and_target_changes() {
  std::string reason;
  std::vector<uint8_t> migrated;

  auto legacy = make_page(33, 255);
  auto defaults = make_page();
  require(!bj_migrate_settings(legacy, defaults, &migrated, &reason),
          "legacy BLHeli_S settings must not be migrated into Bluejay");
  require(reason.find("not compatible Bluejay") != std::string::npos,
          "legacy migration rejection should be explicit");

  auto other_target = make_page(208, 48, "#B_H_30#");
  require(!bj_migrate_settings(other_target, defaults, &migrated, &reason),
          "settings must not migrate across target layouts");
}

void test_preserve_requires_identical_firmware_identity() {
  std::string reason;
  auto current = make_page(208, 48);
  auto same = make_page(208, 48);
  require(bj_can_preserve_settings(current, same, &reason),
          "identical Bluejay settings may be preserved: " + reason);

  auto legacy = make_page(33, 255);
  require(!bj_can_preserve_settings(legacy, same, &reason),
          "BLHeli_S settings must not be preserved into Bluejay");

  auto newer = make_page(209, 48);
  newer[BJ::OFF_SUB_REVISION] = 22;
  require(!bj_can_preserve_settings(current, newer, &reason),
          "settings page must be updated when firmware layout changes");

  auto different_pwm = make_page(208, 96);
  require(!bj_can_preserve_settings(current, different_pwm, &reason),
          "settings page must be updated when PWM frequency changes");
}

void test_migration_preserves_only_compatible_settings() {
  std::string reason;
  auto old_page = make_page(207, 96);
  auto defaults = make_page(208, 48);

  old_page[BJ::OFF_MOTOR_DIRECTION] = 2;
  old_page[BJ::OFF_RPM_POWER_SLOPE] = 11;
  old_page[BJ::OFF_STARTUP_BEEP] = 2;
  old_page[0x30] = 0x12;
  defaults[BJ::OFF_MOTOR_DIRECTION] = 1;
  defaults[BJ::OFF_RPM_POWER_SLOPE] = 9;
  defaults[BJ::OFF_STARTUP_BEEP] = 1;
  defaults[0x30] = 0x34;

  std::vector<uint8_t> migrated;
  require(bj_migrate_settings(old_page, defaults, &migrated, &reason),
          "compatible Bluejay settings should migrate: " + reason);
  require(migrated[BJ::OFF_MOTOR_DIRECTION] == 2, "motor direction should migrate");
  require(migrated[BJ::OFF_RPM_POWER_SLOPE] == 11, "same-family RPM slope should migrate");
  require(migrated[BJ::OFF_STARTUP_BEEP] == 2, "same-family startup beep should migrate");
  require(migrated[BJ::OFF_PWM_FREQUENCY] == 48, "new firmware PWM frequency must win");
  require(migrated[BJ::OFF_LAYOUT_REVISION] == 208, "new layout revision must win");
  require(migrated[0x30] == 0x34, "reserved bytes must come from new defaults");

  auto v09 = make_page(200, 48);
  auto v010 = make_page(201, 48);
  v09[BJ::OFF_RPM_POWER_SLOPE] = 13;
  v010[BJ::OFF_RPM_POWER_SLOPE] = 7;
  require(bj_migrate_settings(v09, v010, &migrated, &reason), "layout 200 to 201 migration should succeed");
  require(migrated[BJ::OFF_RPM_POWER_SLOPE] == 7,
          "RPM slope must use new default when its encoding family changes");
}

} // namespace

int main() {
  test_identity_validation();
  test_migration_rejects_legacy_and_target_changes();
  test_preserve_requires_identical_firmware_identity();
  test_migration_preserves_only_compatible_settings();
  std::cout << "Bluejay settings tests passed\n";
  return 0;
}
