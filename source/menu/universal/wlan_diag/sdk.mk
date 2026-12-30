# Included after ds_rules. Command-line CALICO selects an isolated unmodified copy.
# Compiler/headers/libs/specs are fail-closed pinned by the outer build preflight.
ifeq ($(realpath $(CALICO)),/opt/devkitpro/calico)
$(error This build requires CALICO=/absolute/path/to/isolated/pinned/calico)
endif
ifneq ($(BUILD),$(notdir $(CURDIR)))
.DEFAULT_GOAL := all
.PHONY: wlan-diag-sdk-check
wlan-diag-sdk-check:
	@python3 $(UNIVERSAL)/../tools/host-tests/wlan_diag_sdk.py "$(CALICO)"
$(BUILD): wlan-diag-sdk-check
endif
