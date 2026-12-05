#!/bin/bash
#
# Usage: DevStoneBenchmark.sh <LI|HI|HO|HOmod> <PLATFORM> [THREADS]
#   THREADS: comma- or space-separated list of thread counts, e.g. "1,2,4,8,16"
#            (1: sequential coordinator, 0: one thread per core). Default: "1".
# Optional environment variables: WORKDIR, EXEC, INT_DELAY, EXT_DELAY, NUM_TRIALS.
#
# Results (one line per run, ';'-separated):
#   trial;maxEvents;threads;width;depth;numDeltInts;numDeltExts;numEventExts;simulationTime(s);memory(KiB)

SIMULATOR="xDEVS++"
WORKDIR="${WORKDIR:-/home/jlrisco/${SIMULATOR}}"
EXEC="${EXEC:-${WORKDIR}/DevStone}"

benchmarkName=$1
PLATFORM=$2
THREADS="$(echo "${3:-1}" | tr ',' ' ')"

maxEvents=1
intDelayTime="${INT_DELAY:-0.0}"
extDelayTime="${EXT_DELAY:-0.0}"
numTrials="${NUM_TRIALS:-10}"

loggerPath="${WORKDIR}/${SIMULATOR}.${benchmarkName}.${PLATFORM}.log"
errorPath="${WORKDIR}/${SIMULATOR}.${benchmarkName}.${PLATFORM}.txt"
resultsPath="${WORKDIR}/${SIMULATOR}.${benchmarkName}.${PLATFORM}.results"

rm -f "$errorPath" "$resultsPath"

step=100
if [ "$benchmarkName" == "LI" ] ; then
	maxWidth=1502;
	maxDepth=1502;
elif [ "$benchmarkName" == "HI" ] || [ "$benchmarkName" == "HO" ] ; then
	maxWidth=1102;
	maxDepth=1102;
else
	maxWidth=10;
	maxDepth=10;
	step=1;
fi

# Extracts the value of a "Key: value" line from the simulator output
getValue() {
	grep "^$1" "$loggerPath" | head -1 | cut -d ':' -f 2 | cut -d ',' -f 1 | tr -d '[:space:]'
}

for numTrial in $(seq 1 $numTrials)
do
	for threads in $THREADS
	do
		for width in $(seq 2 $step $maxWidth)
		do
			for depth in $(seq 2 $step $maxDepth)
			do
				/usr/bin/time -v "$EXEC" -b $benchmarkName -w $width -d $depth -m $maxEvents \
					-t $threads -i $intDelayTime -e $extDelayTime > "$loggerPath" 2>> "$errorPath"
				dnt=$(getValue "Num delta_int")
				dxt=$(getValue "Num delta_ext")
				nev=$(getValue "Num event_ext")
				tim=$(getValue "Simulation time")
				mem=$(getValue "MEMORY")
				line="${numTrial};${maxEvents};${threads};${width};${depth};${dnt};${dxt};${nev};${tim};${mem}"
				echo "$line"
				echo "$line" >> "$resultsPath"
			done
		done
	done
done
