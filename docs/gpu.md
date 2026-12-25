# Sharing the graphics card between programs

`swapdeck gpu` lets renders, model servers, simulations and tests take turns on one card, or share it when they fit together. It is an early version: try it in a folder of its own first.

```
swapdeck gpu init --memory 24564
swapdeck gpu run --project films --job "shot 12" --memory 9.7G --load 50 --expected 20m -- python render.py
swapdeck gpu status
```

`run` waits for its turn, starts the program, and gives the turn back however the program ends. Programs that want to handle a turn themselves use `ask --wait`, then `beat` now and then, then `give-back`. `swapdeck gpu --help` lists everything.

## Who goes when

- Jobs run together while their peak memory (plus what the card keeps spare) and their load both fit. A job that doesn't state its memory or load, or says `--alone`, gets the card to itself.
- Higher priority goes first, then whoever asked first. A smaller job may go earlier if by the expected times that delays nobody ahead of it.
- `--at 2h` books a time. Shorter jobs may still use the card until then.
- A job marked `--gives-way` is asked to pause when a higher priority waits. It hears so from `beat`, saves its place, gives the turn back and asks again. Nothing is stopped for it.
- Running longer than `--longest` is reported and stops nothing.
- A turn without a sign of life gets a warning first (`quiet`), and is taken back (`expired`) only if the silence goes on.

## Events

Everything that happens is kept in order, with a number: `asked`, `next`, `granted`, `quiet`, `alive`, `overrunning`, `pause`, `finished`, `failed`, `cancelled`, `expired`. Programs can add their own with `tell`, such as `model-loaded` or `restart-planned`.

```
swapdeck gpu events --reader films                            what's new since this reader last looked
swapdeck gpu events --wait --turn 12 --what granted           return once that has happened
swapdeck gpu events --follow --json                           keep printing
```

A reader that was away gets what it missed, as long as the events are still kept.

## Settings

`rules.json` in the folder holds the cards, the kinds of job with their usual memory, load, times and priority, how long silence is allowed, and how many events to keep. `init` writes a first one. A misspelled setting is an error.

## Good to know

- Nothing stays running for this. The state is a few files, by default in `gpu` next to swapdeck's settings, and each command brings them up to date. So a silent or late job is noticed when the next command looks. A waiting command looks once a second.
- It goes by what jobs say about themselves. It doesn't measure the card, and it doesn't see programs that don't take turns, llama-swap's models included.
- Taking back a turn doesn't stop the program that had it. On Windows, what `run` started ends when `run` is killed. On Linux it may live on.
