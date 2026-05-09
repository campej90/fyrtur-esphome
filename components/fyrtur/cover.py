import esphome.codegen as cg
import esphome.config_validation as cv
from esphome.components import binary_sensor, cover, number, uart
from esphome.const import (
    CONF_ID,
    DEVICE_CLASS_VOLTAGE,
    ENTITY_CATEGORY_CONFIG,
    UNIT_VOLT,
)

DEPENDENCIES = ["uart"]
AUTO_LOAD = ["cover", "binary_sensor", "number"]

fyrtur_ns = cg.esphome_ns.namespace("fyrtur")
FyrturCover = fyrtur_ns.class_(
    "FyrturCover", cover.Cover, cg.Component, uart.UARTDevice
)
FyrturMinVoltageNumber = fyrtur_ns.class_("FyrturMinVoltageNumber", number.Number)

CONF_CALIBRATION_NEEDED = "calibration_needed"
CONF_MIN_VOLTAGE = "min_voltage"

CONFIG_SCHEMA = (
    cover._COVER_SCHEMA.extend(
        {
            cv.GenerateID(): cv.declare_id(FyrturCover),
            cv.Optional(CONF_CALIBRATION_NEEDED): binary_sensor.binary_sensor_schema(
                device_class="problem",
            ),
            cv.Optional(CONF_MIN_VOLTAGE): number.number_schema(
                FyrturMinVoltageNumber,
                unit_of_measurement=UNIT_VOLT,
                device_class=DEVICE_CLASS_VOLTAGE,
                entity_category=ENTITY_CATEGORY_CONFIG,
            ),
        }
    )
    .extend(uart.UART_DEVICE_SCHEMA)
    .extend(cv.COMPONENT_SCHEMA)
)


async def to_code(config):
    var = cg.new_Pvariable(config[CONF_ID])
    await cg.register_component(var, config)
    await cover.register_cover(var, config)
    await uart.register_uart_device(var, config)

    if CONF_CALIBRATION_NEEDED in config:
        sens = await binary_sensor.new_binary_sensor(config[CONF_CALIBRATION_NEEDED])
        cg.add(var.set_calibration_needed_sensor(sens))

    if CONF_MIN_VOLTAGE in config:
        n = await number.new_number(
            config[CONF_MIN_VOLTAGE],
            min_value=4.0,
            max_value=12.0,
            step=0.1,
        )
        cg.add(n.set_parent(var))
        cg.add(var.set_min_voltage_number(n))
