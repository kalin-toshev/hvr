#!/bin/bash

#
# Code disassembler, based on `otool`
# ex: ./disass.sh `which ls`
#
otool -xVvj $1 | tail +3 | cut -c18- | tr '\t' ' ' | grep -E '^[0-9a-f]{8}'
