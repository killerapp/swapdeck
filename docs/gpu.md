# Sharing the graphics card between programs

`swapdeck gpu` lets renders, model servers, simulations and tests take turns on one card, or share it when they fit together. It is an early version: try it in a folder of its own first.

More about swapdeck: the [README](../README.md) and the [website](https://killerapp.github.io/swapdeck/).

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
- A job marked `--gives-way` is asked to pause when a higher priority waits. It hears so from `beat`, saves its place and ends with exit code 10; `run` then gives the turn back, asks again and starts it once more. Nothing is stopped for it.
- Running longer than `--longest` is reported and stops nothing.
- A turn without a sign of life gets a warning first (`quiet`), and is taken back (`expired`) only if the silence goes on. `run` sends signs of life by itself. A script that uses `ask` and `beat` needs `--quiet` longer than its longest step, such as `--quiet 10m`.

A script that can pause looks like this:

```
for each shot not done yet:
    render it
    swapdeck gpu beat %SWAPDECK_TURN%
    if that ended with 10: exit with 10
```

## Others on the card

With `llama_swap` in the settings, its loaded models take their part of the card: their memory while loaded, their load while they answer. A model without a stated memory, or a llama-swap that someone paused or that doesn't answer properly, keeps the card from others. When it loads more than fits beside a running job, the job is told (`crowded`), and pauses if it gives way.

```
"llama_swap": {"url": "http://127.0.0.1:8080", "models": [{"name": "chat", "memory": 12000}]}
```

If llama-swap wants an API key, add `"key_file": "C:\\path\\key.txt"`, a file that holds only the key. Without the right key, llama-swap counts as not answering, and nobody gets the card.

With `turn_folder`, swapdeck joins programs that take turns by creating a folder: it creates that folder before its first job starts and removes it after the last. If someone else has made it, everyone here waits. It never removes a folder it didn't make.

## Events

Everything that happens is kept in order, with a number: `asked`, `next`, `granted`, `quiet`, `alive`, `overrunning`, `pause`, `finished`, `failed`, `cancelled`, `expired`, `crowded`, and for llama-swap `model-loading`, `model-loaded`, `model-idle`, `model-unloaded`, `llama-swap-paused`, `llama-swap-resumed`. Programs can add their own with `tell`, such as `restart-planned`.

```
swapdeck gpu events --reader films                            what's new since this reader last looked
swapdeck gpu events --wait --turn 12 --what granted           return once that has happened
swapdeck gpu events --follow --json                           keep printing
```

A reader that was away gets what it missed, as long as the events are still kept.

## Settings

`rules.json` in the folder holds the cards, the kinds of job with their usual memory, load, times and priority, how long silence is allowed, and how many events to keep. `init` writes a first one. A misspelled setting is an error.

## Good to know

- Nothing stays running for this. The state is a few files, by default in `gpu` next to swapdeck's settings, and each command brings them up to date. So a silent or late job is noticed when the next command looks. A waiting command looks once a second. The same goes for llama-swap's events: they are noticed while some command looks, such as `events --follow`.
- It goes by what jobs and settings say. It doesn't measure the card, and it doesn't see programs that take no turns.
- It never pauses or unloads anything in llama-swap. A chat that arrives while a job runs still loads its model.
- Taking back a turn doesn't stop the program that had it. On Windows, what `run` started ends when `run` ends, also a service left running in the background. On Linux it may live on.
