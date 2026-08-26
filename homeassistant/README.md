# Home Assistant integration

Control the Flight Deck modules from Home Assistant, and from a Home Assistant
Voice Preview Edition by talking to it.

It uses the firmware's existing REST API (`/api/status`, `/api/config`,
`/api/mode`, `/api/identify`, `/reboot`) — no firmware changes, no custom
component, nothing from HACS.

## Files

| File | Goes to | Purpose |
|---|---|---|
| `flight_deck.yaml` | `/config/packages/` | entities, scripts, intents |
| `custom_sentences/en/flight_deck.yaml` | `/config/custom_sentences/en/` | the phrases Assist listens for |
| `tools/voice_setup.py` | run from your PC | applies aliases, areas and Assist exposure |

`custom_sentences` is **not** a package. If you drop it in `/config/packages/`
HA will refuse to start.

## Install

1. Copy the two YAML files to the paths above.

2. `configuration.yaml` must enable packages:

   ```yaml
   homeassistant:
     packages: !include_dir_named packages
   ```

3. **Developer tools → YAML → Check configuration**, then **restart**.
   `rest`, `rest_command`, `template`, `script` and `intent_script` all need a
   restart, not a reload.

4. Do the voice setup below. Until you do, the entities exist but Assist cannot
   hear any of them.

## Voice setup

Three things have to be true before a Voice PE can drive the modules. Only the
first is optional.

### 1. Aliases, areas and exposure

These live in HA's entity registry, not in YAML, so the package cannot set them.
Either run the helper:

```bash
pip install websockets
export HA_TOKEN="<long-lived access token>"        # HA profile → Security

# dry run — prints every change, writes nothing
python tools/voice_setup.py --url http://homeassistant.local:8123

# then, with the rooms your modules are actually in
python tools/voice_setup.py --apply --hub-area "Office" --round-area "Living Room"
```

…or do it by hand in **Settings → Voice assistants → Expose**, following the
entity table below. The helper is idempotent, so re-running after you add a
module is fine.

### 2. Expose few things, and name them well

This is the part people get wrong. Assist matches what you say against the names
and aliases of **exposed** entities, so every extra exposed entity is another
chance to mishear you. `select.flight_deck_hub_source` exposed to voice does
nothing except make "set the flight deck source" collide with everything else
starting "set the flight deck…".

So the package is split in two, and `voice_setup.py` enforces it:

**Tier 1 — expose these ten**

| Entity | Why it earns a voice slot |
|---|---|
| `script.flight_deck_show` | the main one: change what a module displays |
| `script.flight_deck_identify` | flash a screen to tell the modules apart |
| `script.flight_deck_set_range` | radar range in nautical miles |
| `script.flight_deck_set_theme` | colour scheme, incl. night red |
| `script.flight_deck_restart` | reboot |
| `script.flight_deck_refresh` | re-poll now instead of waiting |
| `binary_sensor.flight_deck_hub` | answers "is the flight deck hub on?" |
| `binary_sensor.flight_deck_round` | same, for the round module |
| `button.flight_deck_hub_identify` | direct "find the hub" |
| `button.flight_deck_round_identify` | direct "find the round display" |

**Tier 2 — keep hidden from Assist**

`sensor.flight_deck_*_view`, `sensor.flight_deck_*_settings`,
`select.flight_deck_*_view_select`, `select.flight_deck_*_theme`,
`select.flight_deck_*_source`, `number.flight_deck_*_range`,
`button.flight_deck_*_restart`.

They are for dashboards and automations. Voice reaches every one of those
settings through the tier 1 scripts, which are named the way a person speaks.

### 3. Pick a conversation agent

**Settings → Voice assistants → your pipeline → Conversation agent.** Both paths
work, and the package supports both:

- **Home Assistant (built-in)** — free, instant, offline. Uses
  `custom_sentences/en/flight_deck.yaml`. Recognises the phrasings in the table
  below and nothing else, so if a wording fails, add it to the `lists:` section
  of that file. Reload with **Developer tools → Actions →
  `conversation.reload`**.
- **An LLM agent** — handles wording you never anticipated. It ignores the
  sentence file entirely and instead reads the `description:` and `fields:` on
  each script, which are written for exactly that. Tick "Assist" / prefer
  handling commands locally so the sentences above still get first crack at the
  common phrases and stay free and instant.

### Several Voice PE satellites

Nothing extra to configure — every satellite on the same pipeline shares these
sentences. Give each satellite an area (**Settings → Devices → the Voice PE →
area**) so its other, non-Flight-Deck commands stay room-scoped. Flight Deck
commands are disambiguated by module name ("the hub", "the round display"),
not by which room you are standing in.

If you would rather say "put the weather on the flight deck **in here**", assign
each module's entities to the satellite's area (the `--hub-area` /
`--round-area` flags do this) and add an area-aware sentence using HA's built-in
`{area}` list.

## What you can say

Anything in `(brackets|like|this)` is an alternative; `[square brackets]` is
optional. Leave the module out and it applies to every module.

| Say | Does |
|---|---|
| "put the weather radar on the flight deck" | both modules → weather |
| "show the radar on the round display" | round module → flight radar |
| "switch the hub to departures" | hub → departure board |
| "flight decks zulu clock" | both → Zulu/UTC clock |
| "what's on the flight decks?" | speaks each module's current view |
| "what is the hub showing?" | just that one |
| "find the round display" | flashes it so you can spot it |
| "which one is the hub?" | same |
| "set the flight deck range to 120 nautical miles" | radar range |
| "put the flight decks into night red" | dim red-on-black theme |
| "set the round display colours to amber" | one module's theme |
| "reboot the flight decks" | restart, ~20 s |
| "is the flight deck hub on?" | reachability |

Views understand loose names: *radar / flights / aircraft / traffic* all mean
flight radar; *closest / nearest / detail* mean the flight detail page; *map /
3D* mean the 3D map; *zulu / utc / clock / metar* mean the Zulu clock; *board /
departure board* mean departures.

## Entities

Two sensors per module carry everything, with the rest of each JSON payload as
attributes — a short entity list is what keeps voice accurate.

| Entity | What |
|---|---|
| `sensor.flight_deck_*_view` | current view, in words. Attributes: `mode`, `role`, `ip`, `shape`, `name` |
| `sensor.flight_deck_*_settings` | panel profile. Attributes: `range`, `source`, `theme`, `lat`, `lon`, `role`, `isHub`, `light`, `board`, … |
| `binary_sensor.flight_deck_*` | reachable / not, `device_class: connectivity` |
| `select.flight_deck_*_view_select` | view picker |
| `select.flight_deck_*_theme` | colour theme |
| `select.flight_deck_*_source` | ADS-B source |
| `number.flight_deck_*_range` | radar range, 5–500 nm |
| `button.flight_deck_*_identify` | flash the screen |
| `button.flight_deck_*_restart` | reboot |
| `script.flight_deck_*` | the six voice-facing actions |

Every script takes an optional `module:` field (`All` / `Hub` / `Round`), so
they work as automation actions too:

```yaml
action: script.flight_deck_show
data:
  view: Weather radar
  module: Round
```

## Hosts

Addressed by mDNS name, derived from each board's MAC, so they survive a DHCP
change:

| Host | Board | Called |
|---|---|---|
| `flightdeck-a33bac.local` | 3.5" ST7796 parallel + touch | Hub |
| `flightdeck-a3de6c.local` | 2.1" GC9B72 round | Round |

If your HA container cannot resolve `.local`, replace each host with the
module's IP and give it a DHCP reservation.

## Adding a module

Four places, all marked in the files:

1. `flight_deck.yaml` → `rest:` — copy one module's two resource blocks.
2. `flight_deck.yaml` → `template:` — copy its select / number / button entries.
   Change every `unique_id`.
3. `flight_deck.yaml` → `script:` — add it to the `hosts:` map and the `module`
   selector options in **each** of the six scripts.
4. `custom_sentences/en/flight_deck.yaml` → `lists: fd_module:` — add the names
   you would call it.

Then add it to `PLAN` in `tools/voice_setup.py` and re-run with `--apply`.

## Poking settings directly

`rest_command.flight_deck_config` takes a raw query string, so anything
`/api/config` accepts works — `lat`, `lon`, `range`, `source`, `theme`, `light`,
`role`, `name`, `board`:

```yaml
action: rest_command.flight_deck_config
data:
  host: flightdeck-a33bac.local
  params: "theme=4"
```

**Do not point this at `/save`.** That handler rebuilds every checkbox from the
posted form, so a partial POST silently clears trails, map, airports, touch,
night dim and about twenty other flags. `/api/config` only touches the keys you
send, which is why everything here goes through it.

## Known limits

- **Brightness is not controllable from HA.** `cfg.brightness` is only applied
  by `Set_Backlight()` at panel init on the ST77916 board, and the only endpoint
  that writes it is the unsafe whole-form `/save`. Use the on-screen Quick
  settings page. Making this work needs a firmware change: accept `bright` in
  `hConfig()` and apply it live.
- **No flight data in HA.** The API exposes module state, not the aircraft the
  module can see, so "what's the closest plane?" cannot be answered. That would
  need a new firmware endpoint.
- **No authentication.** The firmware portal is LAN-only by design. These
  entities are exactly as exposed as the portal already is.

## Troubleshooting

| Symptom | Cause |
|---|---|
| "Sorry, I don't understand" | sentence file not in `/config/custom_sentences/en/`, or not reloaded. Check **Settings → Voice assistants → Debug** to see what was heard |
| Assist hears you but picks the wrong entity | too much exposed. Re-run `voice_setup.py --apply` |
| Entities `unavailable` | HA cannot resolve `.local` — swap in IPs |
| View reverts in the UI a second later | normal: the sensor re-polls 2 s after a change, and shows what the module actually did |
| `voice_setup.py` says entities are missing | package not loaded yet — check config and restart HA first |
| Reboot button does nothing | you are on the old package; `/reboot` is POST-only and the first version sent GET |
