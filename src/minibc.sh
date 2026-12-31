#!/bin/sh
export PATH="$PATH:./bin"

set -e

if [ "$1" = "" ]; then

	echo "Usage: minibc <path>"
	exit 1
fi
input_path="$1"
i_path="/tmp/mbc-output.i"
qbe_path="/tmp/mbc-output.qbe"
s_path="/tmp/mbc-output.s"
output_path="${1%.*}"

minibpp "$input_path" "$i_path"
minibc1 "$i_path" "$qbe_path"
qbe -o "$s_path" "$qbe_path"
cc -no-pie -o "$output_path" "$s_path"
