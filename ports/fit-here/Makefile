# MorseOS on the Fit-Here (PhyPlus PHY62xx). Built by firmware/build.sh morseos in the phyplus
# repository, which supplies MK (e-lab's PHY6222 SDK in Docker). OTA=1 links the code at
# 0x11020000. The portable sources come from the top of this repository ($(MOS), built as
# _build/app/mos/...); port/ is what this chip needs instead of the Telink SDK and the LT716
# drivers. bundle.h and apps.c are written by hand for now, not by tools/bundle.py.
MOS        = ../..
TARGET     = fh_morseos
SRC        = main.c port/lcd_phy.c port/system.c port/apps.c port/i2cbb.c \
             mos/core/ui/mos.c mos/lib/morse/morse.c mos/lib/font/font.c mos/lib/icons/icons.c \
             mos/lib/aafont/aafont.c mos/apps/face/face.c mos/apps/info/info.c \
             mos/apps/practice/practice.c mos/lib/chess_engine/chess.c mos/apps/chess/chess_app.c \
             mos/lib/alarms/alarms.c mos/apps/alarm/alarm.c
LIB_SRC    = ble/services.c wallclock/wallclock.c
SDK_EXTRA  = components/driver/adc/adc.c
BLE        = 1
OTA        = 1
SYS_CLK    = SYS_CLK_XTAL_16M
DEBUG_INFO = 0
include $(MK)
INCLUDES += -Iport $(addprefix -I$(MOS)/,core/ui lib/morse lib/font lib/icons lib/aafont \
            lib/rtc lib/battery apps/face lib/chess_engine lib/alarms apps/alarm)

$(BUILD_DIR)/app/mos/%.o: $(MOS)/%.c
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -c $< -o $@
