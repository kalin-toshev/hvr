#!/bin/bash

#
# Decode ARM64 instruction using online disassembler
# ex: ./a64dec_online.sh c03f0010
#
# Note: opcode should be passed in 'big-endian' byte order
#
curl -s -X POST -d "{\"hex\": \"$1\", \"arch\": [\"arm64\"]}" 'https://armconverter.com/api/convert' | jq .asm.arm64[1]
