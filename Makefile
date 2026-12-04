FILES = \
	lib/cut.pl \
	lib/filter.pl \
	lib/libattrib.pl \
	lib/add_column.pl \
	lib/body.pl \
	lib/gxw2consensus.pl \
	lib/libstats.pl \
	lib/tab2feature_gxt.pl \
	lib/modify_column.pl \
	lib/join.pl \
	lib/libset.pl \
	lib/gxw2stats.pl \
	lib/stab2fasta.pl \
	lib/genie_helpers.pl \
	lib/fasta2stab.pl \
	lib/to_upper_case.pl \
	lib/libfile.pl \
	lib/bind.pl \
	lib/libtable.pl \
	lib/transpose.pl \
	nucleosome_prediction.pl

CURR_DIR = $(shell pwd | sed 's/\//\\\//g')

install:
	$(foreach file, $(FILES), \
		mv $(file) tmp; \
		sed 's/EXE_BASE_DIR/$(CURR_DIR)/g' tmp > $(file); \
		rm -f tmp; \
	)
	chmod -R 755 lib bin nucleosome_prediction.pl; \
	chmod 777  models templates; \
	chmod 644 models/* templates/* ; \


# make standalone builds dist/nucleosome_prediction-perl-<version>-<os>-<cpu>, the packaged Perl
# version (see README.md). The C translation is built in C_translation/.
LIBSTDCXX5 ?= lib/libstdc++.so.5

standalone:
	LIBSTDCXX5="$(LIBSTDCXX5)" bash standalone/build.sh

# These run the targets of C_translation/Makefile from here (see C_translation/README.md):
#   make C           build the C translation,
#                    C_translation/dist/nucleosome_prediction-c-<version>-<os>-<cpu>
#   make C-check     test it against the saved checksums of the Perl version's output
#   make C-compare   test it against the Perl version in this directory (about 6 minutes)
#   make C-clean     remove what make C built
#   make both        build both executables: make standalone and make C
C:
	$(MAKE) -C C_translation
	@echo "C translation: $$($(MAKE) -s --no-print-directory -C C_translation print-program)"

C-check C-compare C-clean:
	$(MAKE) -C C_translation $(patsubst C-%,%,$@)

both: standalone C

.PHONY: standalone C C-check C-compare C-clean both
