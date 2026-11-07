PROJECT_NAME = nixie-clock
COMPONENTS = esp esp_ringbuf app_update bootloader bootloader_support esp8266 esptool_py freertos heap log newlib lwip nvs_flash partition_table pthread spi_flash tcpip_adapter wpa_supplicant util
EXTRA_COMPONENT_DIRS = $(PROJECT_PATH)

include $(IDF_PATH)/make/project.mk

# Build RomFS
.PHONY: romfs
romfs:
	npm run build-prod --prefix $(PROJECT_PATH)/meta/web
	$(PROJECT_PATH)/../win/romfs/output/release/romfs.exe -z $(PROJECT_PATH)/meta/web/dist

# Flash App and RomFS
.PHONY: burn
burn: flash romfs
	$(ESPTOOLPY_WRITE_FLASH) 0x200000 $(PROJECT_PATH)/meta/web/dist.rom
