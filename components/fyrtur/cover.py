import esphome.codegen as cg
import esphome.config_validation as cv
from esphome.components import binary_sensor, cover, uart
from esphome.const import CONF_ID

DEPENDENCIES = ["uart"]
AUTO_LOAD = ["cover", "binary_sensor"]

fyrtur_ns = cg.esphome_ns.namespace("fyrtur")
FyrturCover = fyrtur_ns.class_(
    "FyrturCover", cover.Cover, cg.Component, uart.UARTDevice
)

CONF_CALIBRATION_NEEDED = "calibration_needed"

CONFIG_SCHEMA = (
    cover._COVER_SCHEMA.extend(
        {
            cv.GenerateID(): cv.declare_id(FyrturCover),
            cv.Optional(CONF_CALIBRATION_NEEDED): binary_sensor.binary_sensor_schema(
                device_class="problem",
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
