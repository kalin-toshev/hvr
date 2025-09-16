#!/bin/bash

#
# Unpack reference disassembly files and binaries
# making them ready for 'AI assisted' comparison
#

set -e
set -o pipefail

dir=$(dirname $0)

# Check if a64_dasm executable exists
if [ ! -f "$dir/bin/a64_dasm" ]; then
    echo "error: use 'make' command to build a64_dasm tool"
    exit 1
fi

unpack_ref() {
    echo "> Working on $1 ..."
    # reference disassembly files
    unzip -o $dir/../dasm/ref/$1.zip
    unzip -o $dir/../dasm/ref/$1_ref.zip

    # disassemble the raw binary, using dasm tool
    $dir/bin/a64_dasm -o $1.bin | head -n 1000000 > $1_dasm.asm
}

unpack_ref 'bash'
unpack_ref 'kernel'

echo 'Done.'
