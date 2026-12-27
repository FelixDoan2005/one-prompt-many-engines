#!/bin/bash
# snapshot.sh : freezes src, tools and tests for the experiment builds
cd "<REPO>"
rm -rf work/snap.new && mkdir -p work/snap.new/work && cp -r src tools tests work/snap.new/ && cp work/main_dev.cpp work/snap.new/work/
rm -rf work/snap && mv work/snap.new work/snap
