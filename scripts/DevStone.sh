#!/bin/bash
#
# Usage: DevStone.sh <PLATFORM> [THREADS]
#   THREADS: comma-separated list of thread counts, e.g. 1,2,4,8,16 (default: 1)

SIMULATOR="xDEVS++"
WORKDIR="/home/jlrisco/${SIMULATOR}"
PLATFORM=$1
THREADS="${2:-1}"

for BENCH in "HO" ; do
	COMANDO="$WORKDIR/DevStoneBenchmark.sh ${BENCH} ${PLATFORM} ${THREADS}"
	qsub -N ${SIMULATOR}${BENCH} -l q=${PLATFORM}.q -o ${WORKDIR}/${SIMULATOR}.${BENCH}.${PLATFORM}.out -e ${WORKDIR}/${SIMULATOR}.${BENCH}.${PLATFORM}.err $COMANDO
done
