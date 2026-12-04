IPODSIGNER_SRCDIR := $(APPSDIR)/plugins/ipod_signer
IPODSIGNER_BUILDDIR := $(BUILDDIR)/apps/plugins/ipod_signer
IPODSIGNER_FLAGS := -I$(IPODSIGNER_SRCDIR)/trezor \
                    -I$(IPODSIGNER_SRCDIR)/secp256k1/include \
                    -DUSE_BIP39_CACHE=0 -DNDEBUG \
                    -DUSE_EXTERNAL_DEFAULT_CALLBACKS \
                    -DECMULT_WINDOW_SIZE=4 -DCOMB_BLOCKS=2 -DCOMB_TEETH=5

ROCKS += $(IPODSIGNER_BUILDDIR)/ipod_signer.rock
IPODSIGNER_SRC := $(call preprocess,$(IPODSIGNER_SRCDIR)/SOURCES)
IPODSIGNER_OBJ := $(call c2obj,$(IPODSIGNER_SRC))
OTHER_SRC += $(IPODSIGNER_SRC)
OTHER_INC += -I$(IPODSIGNER_SRCDIR)/trezor -I$(IPODSIGNER_SRCDIR)/secp256k1/include
OTHER_INC += -I$(IPODSIGNER_SRCDIR)/qrcode

$(IPODSIGNER_BUILDDIR)/ipod_signer.rock: $(IPODSIGNER_OBJ)
$(IPODSIGNER_BUILDDIR)/ipod_signer.o: $(BUILDDIR)/sysfont.h
$(IPODSIGNER_BUILDDIR)/trezor/bip39.o $(filter %/secp256k1/src/secp256k1.o %/secp256k1/src/precomputed_ecmult.o %/secp256k1/src/precomputed_ecmult_gen.o,$(IPODSIGNER_OBJ)): IPODSIGNER_COMPAT = -include $(IPODSIGNER_SRCDIR)/crypto-compat.h
$(IPODSIGNER_BUILDDIR)/%.o: $(IPODSIGNER_SRCDIR)/%.c
	$(SILENT)mkdir -p $(dir $@)
	$(call PRINTS,CC $(subst $(ROOTDIR)/,,$<))$(CC) $(PLUGINFLAGS) $(IPODSIGNER_FLAGS) $(IPODSIGNER_COMPAT) -ffunction-sections -fdata-sections -c $< -o $@
