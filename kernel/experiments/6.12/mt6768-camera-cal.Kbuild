obj-m += t402aa-camera-cal.o
t402aa-camera-cal-y := eeprom_driver.o eeprom_i2c_common_driver.o eeprom_i2c_custom_driver.o
t402aa-camera-cal-y += cam_cal_list.o eeprom_i2c_dev.o

ccflags-y += -I$(T402AA_VENDOR)/imgsensor/inc
ccflags-y += -I$(T402AA_VENDOR)/cam_cal/inc
ccflags-y += -I$(T402AA_VENDOR)/cam_cal/src/common/v1
ccflags-y += -I$(T402AA_VENDOR)/cam_cal/src/isp4_t
ccflags-y += -I$(T402AA_VENDOR)/imgsensor/src/isp4_t/camera_hw
ccflags-y += -I$(T402AA_VENDOR)/../../i2c/busses
ccflags-y += -I$(srctree)/drivers/i2c/busses
ccflags-y += -DSC202CS_MIPI_RAW -DSC520CS_MIPI_RAW -DSC202CS_MIPI_SUB_RAW
