# MorseOS on the Fit-Here. Built by ../build.sh morseos, which supplies MK. OTA=1 links the code
# at 0x11020000. mos/ holds the portable sources copied from lt716 (firmware/morseos at f5db120),
# port/ what this chip needs instead of the Telink SDK and the LT716 drivers.
TARGET     = fh_morseos
SRC        = main.c port/lcd_phy.c port/system.c port/apps.c port/i2cbb.c \
             mos/core/ui/mos.c mos/lib/morse/morse.c mos/lib/font/font.c mos/lib/icons/icons.c \
             mos/lib/aafont/aafont.c mos/apps/face/face.c mos/apps/info/info.c \
             mos/apps/practice/practice.c
LIB_SRC    = ble/services.c wallclock/wallclock.c
SDK_EXTRA  = components/driver/adc/adc.c
BLE        = 1
OTA        = 1
SYS_CLK    = SYS_CLK_XTAL_16M
DEBUG_INFO = 0
include $(MK)
INCLUDES += -Iport -Imos/core/ui -Imos/lib/morse -Imos/lib/font -Imos/lib/icons -Imos/lib/aafont \
            -Imos/lib/rtc -Imos/lib/battery -Imos/apps/face
