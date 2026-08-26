# Home Assistant integration

`flight_deck.yaml` is a HA **package** that gives you entities for every
Flight Deck module: current mode, role, IP and panel type as sensors, a mode
picker as a `select`, and identify / reboot buttons.

It talks to the firmware's existing REST API (`/api/status`, `/api/config`,
`/api/mode`, `/api/identify`, `/reboot`) — no firmware changes, no custom
component, nothing to install from HACS.

## Install

1. Copy `flight_deck.yaml` into `/config/packages/` on the HA host.

2. Make sure `configuration.yaml` enables packages:

   ```yaml
   homeassistant:
     packages: !include_dir_named packages
   ```

3. **Developer tools → YAML → Check configuration**, then restart HA.
   (`rest`, `rest_command` and `template` all need a restart, not a reload.)

## Hosts

The file addresses modules by their mDNS name, which is derived from each
board's MAC and is therefore stable across DHCP changes:

| Host | Board |
|---|---|
| `flightdeck-a33bac.local` | 3.5" ST7796 parallel + touch |
| `flightdeck-a3de6c.local` | 2.1" GC9B72 round |

If your HA container cannot resolve `.local`, replace each host with the
module's IP and give it a DHCP reservation.

## Entities

| Entity | What |
|---|---|
| `sensor.flight_deck_*_mode` | active mode |
| `sensor.flight_deck_*_role` | hub or satellite |
| `sensor.flight_deck_*_ip` | current address |
| `sensor.flight_deck_*_panel` | resolved board profile |
| `sensor.flight_deck_hub_source` | ADS-B source in use |
| `select.flight_deck_*_display` | change mode |
| `button.flight_deck_*_identify` | flash the screen to find it |
| `button.flight_deck_*_reboot` | restart the module |

## Adding a module

Copy one `rest:` pair, one `select:` and the two `button:` entries, then
change the host and the `unique_id`s. Nothing else is per-module.

## Poking settings directly

`rest_command.flight_deck_config` takes a raw query string, so anything
`/api/config` accepts works:

```yaml
action: rest_command.flight_deck_config
data:
  host: flightdeck-a33bac.local
  params: "light=1"      # portal dark/light; or board=0, source=3, theme=2 ...
```

## Note

The firmware portal has no authentication — it is LAN-only by design. These
entities are as exposed as the portal itself.
