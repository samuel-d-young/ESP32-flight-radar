#!/usr/bin/env python3
r"""voice_setup.py - apply the Flight Deck voice layout to a Home Assistant install.

Aliases, areas and Assist exposure live in HA's entity registry, not in YAML, so
the package cannot set them. This does it over the WebSocket API instead of
about eighty clicks in Settings -> Voice assistants -> Expose.

It is safe to re-run: every operation is idempotent.

    pip install websockets

    # see exactly what would change, touching nothing (default)
    python voice_setup.py --url http://homeassistant.local:8123 --token "$HA_TOKEN"

    # do it, and file each module in a room
    python voice_setup.py --token "$HA_TOKEN" --apply \
        --hub-area "Office" --round-area "Living Room"

Create the token under your HA profile -> Security -> Long-lived access tokens.
Prefer the HA_TOKEN environment variable over --token; a token on the command
line ends up in your shell history.
"""

import argparse
import asyncio
import json
import os
import sys

# entity_id -> what Assist should know about it.
#   expose  True  = tier 1, Assist can hear it
#           False = tier 2, dashboard/automation only. Exposing these actively
#                   makes voice worse: "flight deck source" and "flight deck
#                   range" compete with the sentences you actually say.
#   aliases extra spoken names. Cheap, and the main reason voice fails is that
#           the words someone uses are not the words in the entity name.
PLAN = {
    # --- tier 1: the voice surface -------------------------------------------
    "binary_sensor.flight_deck_hub": {
        "expose": True,
        "area": "hub",
        "aliases": ["hub flight deck", "flight deck hub", "big flight deck",
                    "main flight deck", "radar hub"],
    },
    "binary_sensor.flight_deck_round": {
        "expose": True,
        "area": "round",
        "aliases": ["round flight deck", "flight deck round", "round display",
                    "circular display", "small flight deck"],
    },
    "button.flight_deck_hub_identify": {
        "expose": True,
        "area": "hub",
        "aliases": ["find the hub", "identify the hub", "flash the hub"],
    },
    "button.flight_deck_round_identify": {
        "expose": True,
        "area": "round",
        "aliases": ["find the round display", "identify the round display",
                    "flash the round display"],
    },
    "script.flight_deck_show": {
        "expose": True,
        "aliases": ["flight deck view", "change the flight deck",
                    "set the flight deck"],
    },
    "script.flight_deck_identify": {
        "expose": True,
        "aliases": ["find a flight deck", "identify the flight decks"],
    },
    "script.flight_deck_set_range": {
        "expose": True,
        "aliases": ["flight deck range", "radar range"],
    },
    "script.flight_deck_set_theme": {
        "expose": True,
        "aliases": ["flight deck theme", "flight deck colours",
                    "flight deck colors"],
    },
    "script.flight_deck_restart": {
        "expose": True,
        "aliases": ["reboot the flight decks"],
    },
    "script.flight_deck_refresh": {
        "expose": True,
        "aliases": ["refresh the flight decks"],
    },

    # --- tier 2: hidden from Assist on purpose --------------------------------
    "sensor.flight_deck_hub_view": {"expose": False, "area": "hub"},
    "sensor.flight_deck_hub_settings": {"expose": False, "area": "hub"},
    "sensor.flight_deck_round_view": {"expose": False, "area": "round"},
    "sensor.flight_deck_round_settings": {"expose": False, "area": "round"},
    "select.flight_deck_hub_view_select": {"expose": False, "area": "hub"},
    "select.flight_deck_hub_theme": {"expose": False, "area": "hub"},
    "select.flight_deck_hub_source": {"expose": False, "area": "hub"},
    "select.flight_deck_round_view_select": {"expose": False, "area": "round"},
    "select.flight_deck_round_theme": {"expose": False, "area": "round"},
    "select.flight_deck_round_source": {"expose": False, "area": "round"},
    "number.flight_deck_hub_range": {"expose": False, "area": "hub"},
    "number.flight_deck_round_range": {"expose": False, "area": "round"},
    "button.flight_deck_hub_restart": {"expose": False, "area": "hub"},
    "button.flight_deck_round_restart": {"expose": False, "area": "round"},
}


class HA:
    def __init__(self, ws, apply):
        self.ws, self.apply, self._id = ws, apply, 1

    async def send(self, **payload):
        payload["id"] = self._id
        self._id += 1
        await self.ws.send(json.dumps(payload))
        while True:
            msg = json.loads(await self.ws.recv())
            if msg.get("id") == payload["id"] and msg.get("type") == "result":
                if not msg.get("success"):
                    raise RuntimeError(f"{payload['type']}: {msg.get('error')}")
                return msg.get("result")

    async def write(self, label, **payload):
        """A mutating call. Printed always, sent only with --apply."""
        print(f"  {'APPLY' if self.apply else 'would'}  {label}")
        if self.apply:
            await self.send(**payload)


async def run(args):
    try:
        import websockets
    except ImportError:
        sys.exit("needs the websockets package:  pip install websockets")

    url = args.url.rstrip("/").replace("http://", "ws://").replace("https://", "wss://")
    async with websockets.connect(url + "/api/websocket", max_size=8 * 1024 * 1024) as ws:
        json.loads(await ws.recv())                       # auth_required
        await ws.send(json.dumps({"type": "auth", "access_token": args.token}))
        if json.loads(await ws.recv()).get("type") != "auth_ok":
            sys.exit("authentication failed - check the token")

        ha = HA(ws, args.apply)
        print(f"connected to {args.url}"
              f"{'' if args.apply else '   (dry run - nothing will change)'}\n")

        # ---------------------------------------------------------- areas ----
        wanted_areas = {k: v for k, v in
                        (("hub", args.hub_area), ("round", args.round_area)) if v}
        area_ids = {}
        if wanted_areas:
            existing = {a["name"].lower(): a["area_id"]
                        for a in await ha.send(type="config/area_registry/list")}
            for key, name in wanted_areas.items():
                if name.lower() in existing:
                    area_ids[key] = existing[name.lower()]
                    print(f"  ok     area {name!r} already exists")
                elif args.apply:
                    created = await ha.send(type="config/area_registry/create", name=name)
                    area_ids[key] = created["area_id"]
                    print(f"  APPLY  created area {name!r}")
                else:
                    print(f"  would  create area {name!r}")
            print()

        # ------------------------------------------------------- registry ----
        registry = {e["entity_id"]: e
                    for e in await ha.send(type="config/entity_registry/list")}
        exposure = {}
        try:
            raw = await ha.send(type="homeassistant/expose_entity/list")
            exposure = raw.get("exposed_entities", raw)
        except RuntimeError:
            pass  # older core - we will just set it unconditionally

        touched = missing = 0
        for entity_id, spec in PLAN.items():
            if entity_id not in registry:
                print(f"  MISS   {entity_id} - not in the registry "
                      f"(package not loaded, or the entity was renamed)")
                missing += 1
                continue

            current = registry[entity_id]
            changes = {}

            aliases = spec.get("aliases")
            if aliases and sorted(current.get("aliases") or []) != sorted(aliases):
                changes["aliases"] = aliases

            area_key = spec.get("area")
            if area_key and area_key in area_ids and current.get("area_id") != area_ids[area_key]:
                changes["area_id"] = area_ids[area_key]

            if changes:
                await ha.write(f"{entity_id}: {', '.join(sorted(changes))}",
                               type="config/entity_registry/update",
                               entity_id=entity_id, **changes)
                touched += 1

            want = spec["expose"]
            now = (exposure.get(entity_id) or {}).get("conversation")
            if now != want:
                await ha.write(
                    f"{entity_id}: {'expose to' if want else 'hide from'} Assist",
                    type="homeassistant/expose_entity/expose",
                    entity_ids=[entity_id], assistants=["conversation"],
                    should_expose=want)
                touched += 1

        print(f"\n{touched} change(s){'' if args.apply else ' pending'}"
              f"{f', {missing} entity(s) missing' if missing else ''}")
        if not args.apply and touched:
            print("re-run with --apply to write them")
        if missing:
            print("missing entities usually mean the package has not been loaded yet - "
                  "check configuration and restart HA first")


def main():
    p = argparse.ArgumentParser(description=__doc__,
                                formatter_class=argparse.RawDescriptionHelpFormatter)
    p.add_argument("--url", default=os.environ.get("HA_URL", "http://homeassistant.local:8123"))
    p.add_argument("--token", default=os.environ.get("HA_TOKEN"),
                   help="long-lived access token (or set HA_TOKEN)")
    p.add_argument("--hub-area", help='area for the 3.5in hub, e.g. "Office"')
    p.add_argument("--round-area", help='area for the 2.1in round module')
    p.add_argument("--apply", action="store_true",
                   help="actually write the changes (default is a dry run)")
    args = p.parse_args()
    if not args.token:
        p.error("no token - pass --token or set HA_TOKEN")
    asyncio.run(run(args))


if __name__ == "__main__":
    main()
