.SUFFIXES:
ifeq ($(strip $(PSL1GHT)),)
$(error "Defina PSL1GHT no ambiente")
endif
include $(PSL1GHT)/ppu_rules

.RECIPEPREFIX := >

TARGET    := pong
BUILD     := build
SOURCE    := source
INCLUDE   := include
LIBS      := -lrsx -lgcm_sys -lio -lsysutil -lrt -llv2 -lm

TITLE     := Pong
APPID     := PONG00001
CONTENTID := UP0001-$(APPID)_00-0000000000000000

CFLAGS    = -O2 -Wall -mcpu=cell $(MACHDEP) $(INCLUDES)
LDFLAGS   = $(MACHDEP) -Wl,-Map,$(notdir $@).map

ifneq ($(BUILD),$(notdir $(CURDIR)))

export OUTPUT   := $(CURDIR)/$(TARGET)
export VPATH    := $(foreach dir,$(SOURCE),$(CURDIR)/$(dir))
export BUILDDIR := $(CURDIR)/$(BUILD)
export DEPSDIR  := $(BUILDDIR)

CFILES := $(foreach dir,$(SOURCE),$(notdir $(wildcard $(dir)/*.c)))
export OFILES   := $(CFILES:.c=.o)
export INCLUDES := $(foreach dir,$(INCLUDE),-I$(CURDIR)/$(dir)) -I$(CURDIR)/$(BUILD) -I$(PORTLIBS)/include

.PHONY: $(BUILD) clean pkg

$(BUILD):
> @[ -d $@ ] || mkdir -p $@
> @$(MAKE) --no-print-directory -C $(BUILD) -f $(CURDIR)/Makefile

clean:
> @echo clean ...
> @rm -rf $(BUILD) $(OUTPUT).elf $(OUTPUT).self $(OUTPUT).pkg

pkg: $(BUILD)
> @echo Criando PKG ...
> @mkdir -p $(BUILDDIR)/pkg/USRDIR
> @$(SPRX) $(OUTPUT).elf
> @$(SELF) $(OUTPUT).elf $(BUILDDIR)/pkg/USRDIR/EBOOT.BIN
> @$(SFO) --title "$(TITLE)" --appid "$(APPID)" -f $(SFOXML) $(BUILDDIR)/pkg/PARAM.SFO
> @$(PKG) --contentid $(CONTENTID) $(BUILDDIR)/pkg/ $(OUTPUT).pkg

else

DEPENDS := $(OFILES:.o=.d)
$(OUTPUT).self: $(OUTPUT).elf
$(OUTPUT).elf: $(OFILES)
-include $(DEPENDS)

endif
