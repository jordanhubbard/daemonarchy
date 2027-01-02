#!/bin/sh
ispell -a | awk -f ./script/speller.awk
