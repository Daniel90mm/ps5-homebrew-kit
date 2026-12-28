# Spark Tug

A small game made from `apps/starter`: gather sparks, keep out of the way of comets, three hits end it. It shows what the starter leaves out: a
title, play and game-over screen, and triggers, light and vibration that follow the game.

    python3 scripts/try_laptop.py spark-tug            # play on your computer, pictures in build/try-spark-tug
    bash apps/spark-tug/build.sh                       # build/spark-tug, the folder for the console

Left stick or arrows move, Cross starts and dashes, R2 pulls sparks in, L2 pushes comets away, hold Options to leave.

The game is `game.h`. What is felt is the block "The game, and what it asks for" in `main.cpp`. The other files are the starter's.
An AI (DeepSeek) wrote the game from this repository's guides alone, as a test of them. We then moved it to the improved starter.
Run on one console, firmware 14.40, 27 December 2026: the title screen for 45 seconds, 60 pictures a second, a clean end. Nobody was there to
play, so the play itself, the triggers and saving were only checked on a computer.
