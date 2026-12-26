#!/usr/bin/env python3
"""Cossacks LLM bridge - lets a language model advise the computer players.

The game (built from this repository) writes ``llm_state.json`` into its
folder every few seconds when the file ``llm_bridge.on`` exists there. This
program reads that file, asks a language model what each computer player
should do, and writes the answer to ``llm_orders.txt``, which the game picks
up and turns into ordinary, recorded game commands.

The model is reached through an OpenAI-compatible ``/chat/completions``
endpoint with an ``Authorization: Bearer <token>`` header. That covers a
local Ollama, and the hosted APIs of Anthropic, Google and xAI.

Only the Python standard library is used.

Settings come from three places, later ones win:
  1. built-in defaults,
  2. a JSON file given with --config (see config.example.json),
  3. llm_bridge.cfg in the game folder, written by the game's settings page
     (Options -> AI Adviser). It is read again whenever it changes, so changes
     made in the game take effect without restarting this program.

    python cossacks_llm_bridge.py                      (started by the game)
    python cossacks_llm_bridge.py --config config.json (started by hand)
"""

import argparse
import json
import os
import re
import sys
import time
import urllib.error
import urllib.request

STATE_FILE = "llm_state.json"
ORDERS_FILE = "llm_orders.txt"
SWITCH_FILE = "llm_bridge.on"
LOG_FILE = "llm_bridge.log"
GAME_CFG_FILE = "llm_bridge.cfg"

# Directive numbers and ranges; must match AiDirector.h in the game source.
DIRECTIVES = {"military": (0, 4), "stance": (1, 2), "target": (2, 7), "armysize": (3, 4)}

DEFAULTS = {
    "game_dir": ".",
    "base_url": "http://localhost:11434/v1",
    "model": "qwen3:14b",
    "api_key_env": "COSSACKS_LLM_API_KEY",
    "api_key_file": "",
    "interval_seconds": 45,
    "timeout_seconds": 90,
    "temperature": 0.2,
    "max_tokens": 700,
    "json_mode": True,
    "extra_body": {},
    "stale_state_seconds": 20,
}

SYSTEM_PROMPT = """You advise the computer players in the real-time strategy game \
Cossacks: Back to War (17th/18th century Europe). Each computer player already \
builds its town and army by a fixed script. You do not control units. You only \
set four dials per computer player, and you are asked again about once a minute.

Dials:
- military: 1 = produce as scripted, 2..4 = spend a larger share of the stock \
on army units and build extra barracks and stables. 0 = let the game decide \
from the size of the stock. Raise it when the player is rich, when an enemy \
army is close to its town, or when it is clearly weaker than its enemies. \
Lower it when one resource is almost empty.
- stance: 0 = as scripted, 1 = defend (armies stay near the town), \
2 = attack. Use 1 when many enemy units are near the town and the own army is \
smaller. Do not keep a player on 1 for long without need.
- target: nation number of the enemy to attack first, or null for the nearest \
enemy. Only nations on another team are valid. Prefer the weakest enemy, or \
the one that allies of this player already attack, so that allies strike \
together.
- armysize: 1..4. Armies wait until they are this many times the usual size \
before they march. Use 1 early, 2 or 3 against a strong defender with many \
towers or a large army, so that the player stops sending small groups to die.

Facts about the state you receive: two nations are allies if their team_mask \
values share a bit. peace_time_left > 0 means nobody may attack yet: use the \
time to grow (stance 0, armysize 2 or more). Resources below about 2000 are \
nearly empty, above 40000 is rich.

Answer with one JSON object and nothing else:
{"orders": [{"nation": <number>, "military": <0-4>, "stance": <0-2>, \
"target": <number or null>, "armysize": <1-4>, "reason": "<one short sentence>"}]}
Give exactly one entry for every computer player listed in the question."""


def log(game_dir, text):
    line = time.strftime("%H:%M:%S ") + text
    print(line, flush=True)
    try:
        with open(os.path.join(game_dir, LOG_FILE), "a", encoding="utf-8") as f:
            f.write(line + "\n")
    except OSError:
        pass


def load_config(path):
    cfg = dict(DEFAULTS)
    if path:
        with open(path, "r", encoding="utf-8") as f:
            cfg.update(json.load(f))
    return cfg


def read_game_cfg(game_dir):
    """Reads llm_bridge.cfg ("key=value" lines) written by the game.
    Returns (settings dict, modification time) or (None, None)."""
    path = os.path.join(game_dir, GAME_CFG_FILE)
    try:
        mtime = os.path.getmtime(path)
        with open(path, "r", encoding="ascii", errors="replace") as f:
            lines = f.read().splitlines()
    except OSError:
        return None, None
    raw = {}
    for line in lines:
        if line.startswith("#") or "=" not in line:
            continue
        key, value = line.split("=", 1)
        raw[key.strip()] = value.strip()
    out = {}
    for key in ("base_url", "model", "api_key"):
        if key in raw:
            out[key] = raw[key]
    for key in ("interval_seconds", "enabled"):
        try:
            out[key] = int(raw[key])
        except (KeyError, ValueError):
            pass
    return out, mtime


def apply_game_cfg(cfg, base_cfg, game_cfg):
    """Settings from the game override the defaults and the --config file."""
    cfg.clear()
    cfg.update(base_cfg)
    if game_cfg:
        for key in ("base_url", "model", "interval_seconds", "enabled"):
            if key in game_cfg and game_cfg[key] != "":
                cfg[key] = game_cfg[key]
        cfg["game_api_key"] = game_cfg.get("api_key", "")


def read_token(cfg):
    """The token comes from the game's settings page, the environment or a
    local file, never from the repository and never from the command line."""
    if cfg.get("game_api_key"):
        return cfg["game_api_key"]
    token = os.environ.get(cfg["api_key_env"], "").strip()
    if not token and cfg.get("api_key_file"):
        with open(cfg["api_key_file"], "r", encoding="utf-8") as f:
            token = f.read().strip()
    return token


def read_state(game_dir):
    try:
        with open(os.path.join(game_dir, STATE_FILE), "r", encoding="utf-8") as f:
            return json.load(f)
    except (OSError, ValueError):
        return None


def are_allies(a, b):
    return bool(a["team_mask"] & b["team_mask"])


def build_question(state):
    """Compact, model-friendly view of the game state."""
    nations = []
    for n in state["nations"]:
        nations.append({
            "nation": n["nation"],
            "computer": n["computer"],
            "team_mask": n["team_mask"],
            "resources": n["resources"],
            "units": n["units"],
            "buildings": n["buildings"],
            "enemy_units_near_town": n["enemy_armies"]["units_near_town"],
            "current": n["directives"],
        })
    advise = [n["nation"] for n in state["nations"] if n["computer"] and n["difficulty"] > 0]
    return json.dumps({
        "peace_time_left": state.get("peace_time_left", 0),
        "game_tick": state.get("tick", 0),
        "nations": nations,
        "computer_players_to_advise": advise,
    }, separators=(",", ":")), advise


def call_model(cfg, token, question):
    body = {
        "model": cfg["model"],
        "messages": [
            {"role": "system", "content": SYSTEM_PROMPT},
            {"role": "user", "content": question},
        ],
        "temperature": cfg["temperature"],
        "max_tokens": cfg["max_tokens"],
        "stream": False,
    }
    if cfg.get("json_mode"):
        body["response_format"] = {"type": "json_object"}
    body.update(cfg.get("extra_body") or {})

    headers = {"Content-Type": "application/json"}
    if token:
        headers["Authorization"] = "Bearer " + token
    url = cfg["base_url"].rstrip("/") + "/chat/completions"
    req = urllib.request.Request(url, data=json.dumps(body).encode("utf-8"), headers=headers, method="POST")
    with urllib.request.urlopen(req, timeout=cfg["timeout_seconds"]) as resp:
        data = json.loads(resp.read().decode("utf-8"))
    return data["choices"][0]["message"]["content"] or ""


def extract_json(text):
    """Models wrap JSON in code fences or put reasoning in front of it."""
    text = re.sub(r"<think>.*?</think>", "", text, flags=re.S)
    start = text.find("{")
    end = text.rfind("}")
    if start < 0 or end <= start:
        raise ValueError("no JSON object in the answer")
    return json.loads(text[start:end + 1])


def clamp(value, low, high, default):
    try:
        value = int(value)
    except (TypeError, ValueError):
        return default
    return max(low, min(high, value))


def validate_orders(answer, state, advise):
    """Turns the model's answer into safe directive values.
    Returns {nation: {"military": v, ...}} and a list of reasons."""
    by_id = {n["nation"]: n for n in state["nations"]}
    result = {}
    reasons = []
    orders = answer.get("orders") if isinstance(answer, dict) else None
    if not isinstance(orders, list):
        raise ValueError("answer has no 'orders' list")
    for o in orders:
        if not isinstance(o, dict):
            continue
        nation = o.get("nation")
        if nation not in advise or nation in result:
            continue
        me = by_id[nation]
        target = o.get("target")
        target_value = 0
        if isinstance(target, int) and not isinstance(target, bool) and target in by_id \
                and target != nation and not are_allies(me, by_id[target]):
            target_value = target + 1
        result[nation] = {
            "military": clamp(o.get("military"), 0, 4, 0),
            "stance": clamp(o.get("stance"), 0, 2, 0),
            "target": target_value,
            "armysize": clamp(o.get("armysize"), 1, 4, 1),
        }
        reasons.append("nation %d: %s -- %s" % (nation, result[nation], str(o.get("reason", ""))[:160]))
    return result, reasons


class OrderWriter:
    """Keeps the sequence numbers and the orders the game has not taken yet."""

    def __init__(self, game_dir):
        self.game_dir = game_dir
        self.session = None
        self.seq = 0
        self.pending = []  # (seq, nation, directive number, value)

    def sync(self, state):
        if state["session"] != self.session:
            self.session = state["session"]
            self.seq = state.get("last_seq", 0)
            self.pending = []
        last = state.get("last_seq", 0)
        self.pending = [p for p in self.pending if p[0] > last]
        if self.seq < last:
            self.seq = last

    def add(self, decisions, state):
        """Queues only the directives that differ from what is in effect."""
        current = {n["nation"]: n["directives"] for n in state["nations"]}
        queued = {(p[1], p[2]): p[3] for p in self.pending}
        added = 0
        for nation in sorted(decisions):
            for name in ("military", "stance", "target", "armysize"):
                number, _high = DIRECTIVES[name]
                value = decisions[nation][name]
                in_effect = queued.get((nation, number), current[nation].get(name, 0))
                if name == "armysize" and in_effect == 0:
                    in_effect = 1  # 0 and 1 mean the same
                if value != in_effect:
                    self.seq += 1
                    self.pending.append((self.seq, nation, number, value))
                    added += 1
        return added

    def write(self):
        path = os.path.join(self.game_dir, ORDERS_FILE)
        tmp = path + ".tmp"
        with open(tmp, "w", encoding="ascii") as f:
            f.write("session %d\n" % self.session)
            for seq, nation, number, value in self.pending:
                f.write("%d %d %d %d\n" % (seq, nation, number, value))
        for _attempt in range(10):
            try:
                os.replace(tmp, path)
                return True
            except PermissionError:  # the game is reading the file right now
                time.sleep(0.2)
        return False


def state_is_usable(state, game_dir, cfg):
    if not state or state.get("format") != 1:
        return "no state file from the game yet"
    age = time.time() - os.path.getmtime(os.path.join(game_dir, STATE_FILE))
    if age > cfg["stale_state_seconds"]:
        return "state file is %d s old (no game running?)" % age
    if state.get("mission"):
        return "a mission is running (the adviser only works on random maps)"
    if state.get("paused"):
        return "game is paused"
    return None


def run_once(cfg, token, writer, dry_run=False):
    game_dir = cfg["game_dir"]
    state = read_state(game_dir)
    problem = state_is_usable(state, game_dir, cfg)
    if problem:
        return problem
    writer.sync(state)
    question, advise = build_question(state)
    if not advise:
        return "no computer players to advise"
    started = time.time()
    text = call_model(cfg, token, question)
    decisions, reasons = validate_orders(extract_json(text), state, advise)
    for r in reasons:
        log(game_dir, r)
    # The game went on while the model was thinking: take the fresh state
    fresh = read_state(game_dir)
    if fresh and fresh.get("session") == state["session"]:
        state = fresh
        writer.sync(state)
    added = writer.add(decisions, state)
    if dry_run:
        return "dry run: %d order(s) not written" % added
    if not writer.write():
        return "could not write the orders file"
    return "model answered in %.1f s, %d new order(s), %d waiting for the game" % (
        time.time() - started, added, len(writer.pending))


def main():
    ap = argparse.ArgumentParser(description="LLM adviser for the Cossacks computer players")
    ap.add_argument("--config", help="path to a JSON config file (see config.example.json)")
    ap.add_argument("--once", action="store_true", help="ask the model once and exit")
    ap.add_argument("--dry-run", action="store_true", help="do not write orders")
    args = ap.parse_args()

    base_cfg = load_config(args.config)
    game_dir = base_cfg["game_dir"]
    if not os.path.isdir(game_dir):
        sys.exit("game_dir does not exist: %s" % game_dir)

    cfg = {}
    game_cfg, game_cfg_mtime = read_game_cfg(game_dir)
    apply_game_cfg(cfg, base_cfg, game_cfg)
    token = read_token(cfg)

    switch = os.path.join(game_dir, SWITCH_FILE)
    if game_cfg is None and not os.path.exists(switch):
        # Without settings from the game, starting the bridge switches it on
        open(switch, "w").close()
        log(game_dir, "created %s (delete it to switch the bridge off in the game)" % SWITCH_FILE)
    log(game_dir, "bridge started: %s, model %s, token %s" % (
        cfg["base_url"], cfg["model"], "set" if token else "not set"))

    writer = OrderWriter(game_dir)
    last_message = None
    while True:
        new_cfg, new_mtime = read_game_cfg(game_dir)
        if new_mtime != game_cfg_mtime:
            game_cfg, game_cfg_mtime = new_cfg, new_mtime
            apply_game_cfg(cfg, base_cfg, game_cfg)
            token = read_token(cfg)
            log(game_dir, "settings from the game: %s, model %s, token %s" % (
                cfg["base_url"], cfg["model"], "set" if token else "not set"))
        if cfg.get("enabled", 1) == 0:
            message = "the adviser is switched off in the game"
            if message != last_message:
                log(game_dir, message)
                last_message = message
            if args.once:
                break
            time.sleep(5)
            continue
        try:
            message = run_once(cfg, token, writer, args.dry_run)
        except urllib.error.HTTPError as e:
            message = "the model server answered HTTP %d %s" % (e.code, e.reason)
        except (urllib.error.URLError, OSError) as e:
            message = "cannot reach the model server: %s" % e
        except (ValueError, KeyError, IndexError, TypeError) as e:
            message = "unusable answer from the model: %s" % e
        if message != last_message or args.once:
            log(game_dir, message)
            last_message = message
        if args.once:
            break
        waiting = message.startswith(("no state", "state file", "game is paused", "a mission",
                                      "no computer players"))
        time.sleep(5 if waiting else cfg["interval_seconds"])


if __name__ == "__main__":
    main()
