#!/bin/bash

#
# Code (text) extractor tool
# ex: ./extbin.sh `which ls` ls.bin
#
#     ./extbin.sh /System/Library/Kernels/kernel.release.t6031 kernel.bin
#     (kernel location can be obtained by `pcw -I`)
#
otool -x $1 | tail +3 | cut -c17- | xxd -p -r | hexdump -v -e '1/4 "%08x " "\n"' | xxd -r -p >$2

