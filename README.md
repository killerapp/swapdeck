<h1><img src="docs/logo.svg" width="36" alt=""> swapdeck</h1>

**See what your GPU is doing, without NVIDIA's overlay.** On Windows, swapdeck's overlay is a small strip over your other windows with the card's load, temperature and memory, the processor, the loaded model and its speed. Right-click it to pause or unload the model and to see the engine running it.

You don't need Ollama to run and manage local models either: [llama-swap](https://github.com/mostlygeek/llama-swap) runs them, and swapdeck's window, and on Windows its overlay, show and control what it is doing.

**[Website](https://killerapp.github.io/swapdeck/)** · [Install](#install) · [Releases](https://github.com/killerapp/swapdeck/releases) · [Taking turns on the card](docs/gpu.md)

![The overlay answering two requests, then paused, then loading a model again](docs/overlay.gif)

![The overlay in four states](docs/overlay.png)

*The Windows overlay's own drawing code, run under Wine on Linux with made-up readings. The overlay is Windows only, and off until you switch it on. NVIDIA's overlay also records and does much more: swapdeck's is for keeping an eye on the card and your models, and [takes far less to leave on](#how-lean-it-is).*

## Install

**You need [llama-swap](https://github.com/mostlygeek/llama-swap) first**, running with at least one model in its config. swapdeck shows and controls it, and runs no models itself.

**Linux x64**, Ubuntu 24.04 or newer:

```
curl -fLo /tmp/swapdeck.deb https://github.com/killerapp/swapdeck/releases/download/v0.20.0/swapdeck_0.20.0_amd64.deb && sudo apt install /tmp/swapdeck.deb
```

**Windows x64:** [download the ZIP](https://github.com/killerapp/swapdeck/releases/download/v0.20.0/swapdeck-0.20.0-windows-x64.zip), unpack it and open `swapdeck.exe`. The program isn't signed, so Windows may warn you the first time.

On Linux swapdeck has been tried with X11 only, and the overlay is missing. Other files are on [Releases](https://github.com/killerapp/swapdeck/releases).

swapdeck's window, on Windows and Linux, is where you set up models and chart what your machine has been doing:

![A tour of swapdeck: pausing everything with two requests running, resuming, loading a model, then the Models and Analytics pages](docs/tour.gif)

*Demo data, recorded on Linux: a real llama-swap with stand-in models and made-up card readings. The model names are made up.*

**[Watch the launch film](https://youtu.be/zMpdAfUvf5M)** (1:17, no voice).

> **swapdeck is an early version (alpha).** It has been used on one Windows 11 PC with an NVIDIA RTX 4090 and llama-swap v286. Expect rough edges elsewhere, and please [open an issue](https://github.com/killerapp/swapdeck/issues) with what breaks.
>
> It works on top of llama-swap, with whatever engines your models already run on. It is a separate project from [blama](https://github.com/killerapp/blama), an engine also written in Blood, and you don't need blama to use it.

**Not tried yet:** a real machine with more than one graphics card, other graphics cards in the overlay, llama-swap versions other than v286, and an SSH connection from Windows to another computer. `swapdeck gpu` has run one real job on a card.

## Start it

With llama-swap running, open swapdeck. It looks for llama-swap at `http://127.0.0.1:8080`. For another address, a computer reached over SSH or an API key, click **Connected** at the top left, or start it like this:

```
swapdeck --url http://127.0.0.1:9292 --key-file path/to/api-key.txt
```

The key file holds only the key. swapdeck remembers where the file is, never the key. Without a key file it uses the `LLAMA_SWAP_API_KEY` environment variable.

## How lean it is

The overlay takes about **2 MB** in Task Manager, a fifth of a second of processor time a minute, and **no measurable GPU**. It is drawn by the processor, and only when something on it changes. On Windows the whole program is one 5 MB file with nothing to install.

| Over a minute | swapdeck overlay | NVIDIA's overlay processes |
|---|---|---|
| Memory in Task Manager | 1.6 MB | 130 MB |
| Private bytes | 9 MB | 591 MB |
| Processor time | 0.22 s | 0.86 s |
| GPU use, average | 0% | 0.07% |

These are medians of three 60-second runs on 24 December 2026, side by side on the same PC: swapdeck 0.7.1 and NVIDIA Overlay 11.0.8 (its five processes added together) on Windows 11 with a Core i9-13900KF and an RTX 4090. The card was nearly idle and llama-swap was answering no requests. NVIDIA's overlay also records and does much more, so this shows what each costs to leave on, not which is better made.

The main window draws with the graphics card, as most apps do. Open on the same PC it took 83 MB in Task Manager and 0.3% of one processor core. You can close it and keep the overlay.

The overlay does more since then. On 25 December 2026, three more runs of 0.9.7 on that PC gave medians of 1.8 MB in Task Manager, 14 MB of private bytes, 0.17 seconds of processor time and 0% GPU. NVIDIA's overlay wasn't running then, so the table keeps the older pair.

With the card working hard it costs the same: 0.7.4, over three more runs of about a minute with the card mostly at 85 to 100% in two of them, took 1.6 MB, 0.17 seconds of processor time and 0% GPU.

On an NVIDIA card the overlay's GPU number comes from the small library that ships with the driver, the mean of its last two readings. Over two separate minutes on a nearly idle card it averaged 3.9% and 6.2% where `nvidia-smi` averaged 3.9% and 5.7%. Other cards use Windows' own count, which can read low when the work comes in many short pieces.

## One address, any engine

llama-swap gives your local models one address and starts the right one when a request asks for it. Each model has its own start command, so one can run on llama.cpp, the next on vLLM and another on a build you made yourself.

[Ollama](https://github.com/ollama/ollama) is easier to set up, and picks between the engines it comes with, [llama.cpp](https://github.com/ollama/ollama#supported-backends) and [MLX](https://docs.ollama.com/development). llama-swap suits you if you want to choose the engine, its version and its options for each model.

llama-swap does all of that swapping, and has a web page of its own. swapdeck is the desktop window on top of it.

## What it does

- **Overlay** (Windows, off by default) is a strip over your other windows with the card, the processor and the loaded model. Switch it on from any page, then drag it anywhere. Right-click it to pause (for a while or until you resume), add 30 minutes to a timed pause, resume, unload the model, leave out the CPU, change its size or turn it off. It keeps one width, a line along its bottom runs down with a timed pause, and dragged near a screen edge it snaps to it. With more than one graphics card it shows the biggest; "Show all graphics cards" in the right-click menu adds the others on the same line. An icon beside the clock goes with it: point at it for what is loaded, click it to open swapdeck, or right-click it for the same menu. "Hide the strip, keep the tray icon" leaves only the icon.
- **Connected** names the llama-swap this window talks to. Click it to see where its config file, models and engines are and to manage them, and to add other servers and switch between them. A server is on this computer, reached over SSH, or at a web address. Over SSH you can change its settings too. At a web address you can watch and pause it, but not change its files.
- **Live** pauses and resumes everything or one model, stops a running request, and shows each graphics card's last hour. Each model is labelled with the engine it runs on. Each running request shows which app sent it, when the app says so. Requests that wait for another model are listed apart, in the order they will be served, with what each waits for. A loaded model says how much of its context the last answered request used. An image or video being made in the background is listed too, with how far it is, when llama-swap follows it (v286 and newer for `/v1/videos`, v287 for stable-diffusion.cpp).
- **Why a model didn't load** is on its row and its page: out of memory, a missing or damaged file, a refused option and so on, with the engine's own line. When memory ran out it offers half the context, and shows the change to the config before saving it.
- **Connect an app** gives ready-to-copy settings for Claude Code, omp, Open WebUI, a Python script or anything that speaks OpenAI's API.
- **Models, on this computer and find more** lists the GGUF files in your models folder with their size, quantisation, the llama-swap models that use them and an estimate of whether they fit your card. Badges say which can call tools, think first or see pictures. It finds and downloads more from Hugging Face, checks each file against its SHA-256, and deletes a model after asking.
- **Models, set up** edits llama-swap's config file: context length, GPU layers, how long a model stays loaded, how many requests it takes at once, names, adding and removing. Comments and settings swapdeck doesn't know stay as they are. You see the exact lines before anything is saved, a copy is kept next to the file, and Undo goes back.
- **Models, engines** shows which llama.cpp build each model runs on, whether it can take images, which builds are on disk, and whether GitHub has a newer one, when you press the button or, if you turn that on, when you open Models. It can download the newer one beside those you have: it is checked against GitHub's SHA-256, gets its own folder, and changes no model until you say so. Move all your models to a build in one go, or one at a time, and back the same way, after seeing the lines that change. A build that llama-swap's config doesn't name can be deleted after a question. Builds are listed with the day they were made, and blama's also with the time and commit. It also lists builds of [ninfer](https://github.com/JGamboa/ninfer-4090-windows), an engine for the RTX 4090, and adds a model in its `.ninfer` format to llama-swap. Newer blama and ninfer releases are downloaded and moved to the same way (ninfer on Windows only).
- **Models, queue** explains how llama-swap picks the next request and sets a priority for each model, through the same review and copy as Set up.
- **Analytics** charts requests, tokens and speed over the last hour to 30 days, for every model or one. **Time** shows how long requests waited, read and wrote, the typical and slow answer, and how many of a drafter's guesses were kept.
- **Activity** and **Logs** list finished requests and what llama-swap and the models print.
- **`swapdeck gpu`** (early version) lets renders, tests and other programs take turns on the card, or share it when they fit together, from the command line and without a window. See [docs/gpu.md](docs/gpu.md).
- **Keep usage history** (off by default) saves each request's time, model, status, token counts and speed on your computer, so analytics outlast a llama-swap restart. Prompts and answers are never saved.

![Live while paused: models unloaded, clients refused, and a Resume button](docs/paused.png)

![Connect an app, with the address and model name ready to copy](docs/connect.png)

![The exact lines of llama-swap's config that will change, before anything is saved](docs/review.png)

![The connected server and the other ones](docs/connected.png)

![The models on disk, and whether each fits the card](docs/models.png)

![Analytics for the last 24 hours](docs/analytics.png)

## The core, and what's optional

Managing llama-swap is the core of swapdeck: seeing what runs, pausing it, and changing its models, engines and settings. The parts below are extras. swapdeck works the same if you never touch them.

### The queue

The queue is llama-swap's own. When a request asks for a model that isn't loaded, llama-swap holds it until that model has its turn, and its *scheduler* picks who goes next. swapdeck schedules nothing. It adds two views:

- **Waiting**, on Live, shows up only while requests wait. It names the app and model of each, how long it has waited and what for. llama-swap's events list the requests in progress but not which of them wait, so swapdeck takes one whose model isn't ready to be waiting.
- **Models, queue** explains the scheduler's rules and sets a priority for each model in llama-swap's config file. Without priorities, whoever has waited longest goes first.

`swapdeck gpu` is separate from this. It shares the card between programs and doesn't reorder llama-swap's requests.

### blama

[blama](https://github.com/killerapp/blama) is an engine written in Blood, like swapdeck, and is alpha too. You don't need it: your models stay on the engine you chose.

If a build of it sits in a folder beside your other engines, **Models, engines** lists it. **Try on blama** then adds a second entry, such as `my-model-blama`, next to a model that `llama-server` runs from a file. You see the lines first, and the original entry stays as it is. blama runs Llama-style models and Muse Glimmer. Other kinds won't start.

### MCP

llama-swap answers AI tools that speak MCP at `/api/mcp`. They can read its documentation, its source code and the settings in use, with the keys it recognises hidden. They can't change anything there.

swapdeck uses one of those tools, `config__get_config`, for one thing: showing the settings of a llama-swap at a web address, where it can't reach the config file. It asks when you open Models, and shows only the parts of a command it knows to be harmless. If llama-swap's Help page is turned off, `/api/mcp` is off too, and only that view is lost. swapdeck has no MCP server of its own.

## Good to know

- It was written against llama-swap v286. Older versions may lack some of what it reads.
- SSH goes through this computer's own `ssh`, with your keys and known computers. swapdeck stores no password, so `ssh` has to get in without asking for one. It doesn't download models or engines onto another computer yet.
- With an `https://` address, swapdeck connects through the system's `curl` and checks the certificate. With `http://`, your key and everything else travel unencrypted, so use that on your own machine or a network you trust.
- llama-swap v286 doesn't report its queue. swapdeck works it out from which models are loaded, and the order from the config file, so for a llama-swap on another computer the waiting requests have no order numbers.
- llama-swap tells what engine a model runs on only while it runs, so a model has no label until swapdeck has seen it loaded.
- A pause in llama-swap is shared by everything that uses it. swapdeck asks before a pause that would cut off running requests, and before it resumes a pause that something else started or also asked for. It learns of a second ask from llama-swap's log, so not when `logLevel` is `warn` or `error`.
- A timed pause ends by itself only while the overlay is open and llama-swap's log shows that nothing else asked for a pause. With `logLevel` at `warn` or `error` it never does.
- With usage history on, requests that finish while swapdeck is closed are picked up next time, unless llama-swap restarted in between.
- The overlay can name an engine that uses the card without llama-swap, but not one inside WSL or Docker.
- The overlay's "GB in RAM" is what an engine keeps in the computer's memory once the card is full. It can't see engines that run as `python`.
- The overlay has been tried only on an NVIDIA card. It can't show over a game in exclusive full screen.
- llama-swap's address doesn't tell where its config file or the models are. For a llama-swap on the same computer, swapdeck looks at the command it was started with and opens both. It changes nothing there until you say so. For a llama-swap on another computer, add its SSH address to change its settings and models from here. Without SSH, Models shows its settings to look at only. Words of a command that swapdeck doesn't know to be harmless are counted, not shown.
- Downloads use the `curl` and `tar` that Windows comes with. Nothing goes online until you search, download or check for builds or updates, unless you turn on "Check when I open Models" or "Check for updates by itself". Closing the window stops a download and keeps what has arrived, and the Models page offers to continue it.
- An unfinished download is `name.gguf.part` with a small `name.gguf.part.json` beside it, in the models folder.
- **Settings** can check for a newer swapdeck, when you press the button or, if you turn that on, at the start and once a day. On Windows, Update downloads it from this repository's releases, checks it against GitHub's SHA-256 and tries that it starts, and Restart to update puts it in place of `swapdeck.exe`, and brings the overlay back too. Only the program is replaced, not the other files from the zip. The old one stays as `swapdeck.exe.old` until the next start. The program isn't signed, so that check covers what GitHub serves, not who built it. On Linux swapdeck doesn't update itself: it gives you the install command. What's new comes from the release's notes.
- `HF_ENDPOINT` points swapdeck at a Hugging Face mirror.
- Settings and history live in `%APPDATA%\swapdeck` on Windows and `~/.config/swapdeck` elsewhere.
- llama-swap needs a restart to read a changed config file, unless it was started with `-watch-config`. Then it reloads at once, which unloads every model and cuts off running answers.
- Apps are named by what they send: an `X-Title` header, or else their `User-Agent`. Anyone can send any name, so don't treat it as proof.

## Build it

swapdeck is written in [Blood](https://github.com/anomalyco/blood), with one C file for the overlay's window. You need Blood 0.0.30 and what it needs itself: LLVM, plus Visual Studio's build tools on Windows.

```
git clone https://github.com/killerapp/swapdeck
cd swapdeck
blood pkg fetch
blood test
blood build swapdeck.main -o swapdeck.exe
.\win\icon.ps1 swapdeck.exe
```

The last line gives the file its icon, which the build doesn't ask Blood to do yet.

On Linux, leave out `-o swapdeck.exe` and the icon line. You also need clang 19 or newer, [wgpu-native](https://github.com/gfx-rs/wgpu-native/releases) v29 in `/usr/local/include/webgpu` and `/usr/local/lib`, and a Vulkan driver. On Ubuntu 24.04 this has worked:

```
sudo apt install clang-20 libwayland-dev libfreetype-dev libharfbuzz-dev libfontconfig-dev libxkbcommon-dev libxcb1-dev libxcb-randr0-dev mesa-vulkan-drivers
export BLOOD_CC=/usr/bin/clang-20
blood pkg fetch
blood test
blood build swapdeck.main -o swapdeck
```

The program is in `src/`, its tests in `tests/` under the same folder names, the overlay's C file and the icon in `win/`, and the website in `site/`.

| File | What is in it |
|---|---|
| `src/app/wire.blood` | the shapes llama-swap sends |
| `src/app/link.blood` | the network tasks |
| `src/servers/secure.blood` | `https://` addresses, through curl |
| `src/servers/remote.blood`, `src/servers/remote_view.blood` | the settings of a llama-swap on another computer without SSH |
| `src/servers/server.blood` | the list of servers, and going from one to another |
| `src/servers/server_form.blood`, `src/servers/server_view.blood` | the page behind Connected, and the form that adds a server |
| `src/servers/ssh.blood`, `src/servers/sftp.blood`, `src/servers/away.blood` | the SSH connection, the files at its other end, and the work on them |
| `src/app/deck.blood` | the app's state, and what each click and each piece of news does to it |
| `src/app/engine.blood` | telling which engine a model runs on |
| `src/app/apps.blood` | telling which app sent a request |
| `src/app/connect.blood` | the Connect an app panel |
| `src/app/why.blood` | telling why a model didn't load, from the log |
| `src/models/conf.blood` | editing llama-swap's config file |
| `src/models/setup.blood` | the state of the page that does it, and saving |
| `src/models/conf_view.blood` | how that page looks |
| `src/models/library.blood` | the model files on disk: names, headers, the fit estimate, deleting |
| `src/models/hub.blood` | Hugging Face and downloads, through curl |
| `src/models/library_deck.blood`, `src/models/library_view.blood` | what the Library page knows, and how it looks |
| `src/models/builds.blood`, `src/models/builds_view.blood` | the Engines page: llama.cpp builds in use, on disk and on GitHub |
| `src/models/ninfer.blood` | ninfer builds, and models in its format |
| `src/models/others.blood` | newer releases of blama and ninfer |
| `src/models/queue.blood`, `src/models/queue_view.blood` | which requests wait, and the priorities |
| `src/models/guess.blood` | suggesting where the config file and the models are |
| `src/models/depot.blood` | downloading an engine build |
| `src/app/spent.blood` | where the time of finished requests went |
| `src/app/history.blood` | the usage history swapdeck keeps when asked to |
| `src/gpu/gpu.blood`, `src/gpu/gpu_book.blood`, `src/gpu/gpu_outside.blood`, `src/gpu/gpu_command.blood` | `swapdeck gpu`: the rules, the files, who else is on the card, the commands |
| `src/overlay/overlay.blood`, `win/overlay.c` | the Windows overlay |
| `win/icon.ps1`, `win/swapdeck.ico` | the program's icon |
| `win/swapdeck.iss` | the Windows installer |
| `linux/deb.sh` | makes the Linux `.deb` from a release's `tar.gz` |
| `src/app/view.blood` | the window |
| `src/app/main.blood` | settings, command line, and the loop joining them |
| `src/app/update.blood` | updating swapdeck itself |

### Releases

1. Every pull request has a **Release note**: a sentence or two for the people who use swapdeck, or "none".
2. Set `VERSION` in `src/app/main.blood` and push a tag such as `v0.15.0`. The [workflow](.github/workflows/windows.yml) builds the zip and the Windows installer and makes a draft release with notes from those sentences, and from the title where there is no sentence.
3. Read the draft, change what you like and publish it. Nobody is offered the update before that. The app shows what is above "All changes" under What's new.

With an `ANTHROPIC_API_KEY` secret in the repository, Claude first shortens the notes to a few lines. Without one, or if that fails, they are used as they are. `bash .github/release-notes.sh v0.15.0 main` shows the notes a release would get now.

### Website

The [website](https://killerapp.github.io/swapdeck/) is `site/index.html`, with the pictures it shows taken from `docs/`. To put a change online, merge it and start the [workflow](.github/workflows/site.yml) by hand (Actions, Website, Run workflow).

## Schedulers: help wanted

llama-swap v286 has one scheduler, `fifo`. Others could suit some machines better, for example one that waits a little before it unloads a model that was just used. swapdeck's owner has chosen to keep schedulers and features like them out of the core, and would like the community to shape a small, reasonable set. Pull requests are welcome, and so are comments and ideas in an [issue](https://github.com/killerapp/swapdeck/issues), with or without code.

A scheduler has two halves:

1. **The scheduling happens in llama-swap**, in Go, behind the `Scheduler` interface in `internal/router/scheduler`. swapdeck can't add one by itself, and llama-swap v286 won't start if its config names a scheduler it doesn't have. Read llama-swap's [contributing guide](https://github.com/mostlygeek/llama-swap/blob/main/CONTRIBUTING.md) first: it prefers an issue before a pull request for new features.
2. **swapdeck explains it and edits its priorities.** That half goes here:
   - Describe its rules in `rules_of` in `src/models/queue.blood`, a short sentence each. That also turns on the priority controls, which edit `routing.scheduler.settings.<name>.priority`. If your scheduler has no priorities there, change `queue_page` in `src/models/queue_view.blood` to leave them out.
   - Live numbers the waiting requests only for `fifo`. If yours has an order that swapdeck can work out, teach it to `Deck.waiting`. If not, leave the numbers off.
   - Add tests to `tests/models/queue_tests.blood` for the rules, the order if you show one, and priorities that are set and taken out again without touching the rest of the file. Run `blood test`.

In the pull request, say which llama-swap version or branch has the scheduler, what problem it solves, how it compares with `fifo` on the same requests, and whether a request can be kept waiting forever. swapdeck shouldn't offer a scheduler that the llama-swap in use may not have.

## Licence

[MIT](LICENSE). The program contains parts of Blood's library, whose notices are in the download's `licenses` folder. swapdeck isn't part of llama-swap, and isn't connected with the card-trading app called SwapDeck.
