#!/usr/bin/env python3
"""Self-test of the bridge without the game and without a real model.

Starts a tiny fake model server on localhost, writes a fake llm_state.json
into a temporary folder, runs the bridge once and checks llm_orders.txt.

    python selftest.py
"""

import http.server
import json
import os
import sys
import tempfile
import threading

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import cossacks_llm_bridge as bridge

TOKEN = "test-token-123"
seen = {}

# The fake model answers like a small local model often does: reasoning in
# front, a code fence around the JSON, and several mistakes in the orders.
ANSWER = """<think>Nation 2 is rich, nation 0 is the human.</think>
```json
{"orders": [
  {"nation": 2, "military": 9, "stance": 1, "target": 0, "armysize": 3, "reason": "rich, enemy near town"},
  {"nation": 3, "military": 2, "stance": 0, "target": 2, "armysize": "x", "reason": "target is an ally"},
  {"nation": 0, "military": 4, "stance": 2, "target": 2, "armysize": 4, "reason": "human player"},
  {"nation": 2, "military": 1, "stance": 0, "target": null, "armysize": 1, "reason": "duplicate"}
]}
```"""


class Handler(http.server.BaseHTTPRequestHandler):
    def do_POST(self):
        seen["path"] = self.path
        seen["auth"] = self.headers.get("Authorization")
        seen["body"] = json.loads(self.rfile.read(int(self.headers["Content-Length"])))
        data = json.dumps({"choices": [{"message": {"role": "assistant", "content": ANSWER}}]}).encode()
        self.send_response(200)
        self.send_header("Content-Type", "application/json")
        self.send_header("Content-Length", str(len(data)))
        self.end_headers()
        self.wfile.write(data)

    def log_message(self, *args):
        pass


def nation(nid, computer, mask, gold, near):
    return {"nation": nid, "computer": computer, "team_mask": mask, "difficulty": 2,
            "resources": {"wood": 50000, "gold": gold, "stone": 60000, "food": 90000, "iron": 45000, "coal": 41000},
            "units": {"peasants": 60, "infantry": 80, "cavalry": 10, "artillery": 2, "ships": 0},
            "buildings": {"total": 20, "towers": 1, "barracks_and_stables": 2, "market": True},
            "town": {"x": 20, "y": 30},
            "enemy_armies": {"count": 2, "units": 150, "units_near_town": near},
            "directives": {"military": 0, "stance": 0, "target": 0, "armysize": 0}}


def main():
    server = http.server.HTTPServer(("127.0.0.1", 0), Handler)
    threading.Thread(target=server.serve_forever, daemon=True).start()

    with tempfile.TemporaryDirectory() as game_dir:
        state = {"format": 1, "session": 4711, "tick": 9000, "paused": False, "peace_time_left": 0,
                 "mission": False, "last_seq": 0,
                 "nations": [nation(0, False, 1, 3000, 0),      # human, alone
                             nation(2, True, 12, 45000, 120),   # computer, allied with 3
                             nation(3, True, 12, 800, 0)]}      # computer, allied with 2
        with open(os.path.join(game_dir, bridge.STATE_FILE), "w") as f:
            json.dump(state, f)

        cfg = dict(bridge.DEFAULTS)
        cfg.update({"game_dir": game_dir, "base_url": "http://127.0.0.1:%d/v1" % server.server_port})
        writer = bridge.OrderWriter(game_dir)
        print(bridge.run_once(cfg, TOKEN, writer))

        with open(os.path.join(game_dir, bridge.ORDERS_FILE)) as f:
            lines = f.read().split("\n")
        print("\n".join(lines))

        checks = [
            ("request goes to /v1/chat/completions", seen["path"] == "/v1/chat/completions"),
            ("bearer token is sent", seen["auth"] == "Bearer " + TOKEN),
            ("model name is sent", seen["body"]["model"] == cfg["model"]),
            ("session line comes first", lines[0] == "session 4711"),
            # nation 2: military 9 is cut to 4, stance 1, target nation 0 -> 1, armysize 3
            ("nation 2 orders", lines[1:5] == ["1 2 0 4", "2 2 1 1", "3 2 2 1", "4 2 3 3"]),
            # nation 3: only military changes; the ally is refused as a target,
            # the broken armysize falls back to 1, which equals the default 0
            ("nation 3 orders", lines[5:7] == ["5 3 0 2", ""]),
            ("human player gets no orders", not any(l.split()[1:2] == ["0"] for l in lines[1:] if l)),
        ]

        # Second round: the game has taken orders 1-4 and they are in effect
        state["last_seq"] = 4
        state["nations"][1]["directives"] = {"military": 4, "stance": 1, "target": 1, "armysize": 3}
        with open(os.path.join(game_dir, bridge.STATE_FILE), "w") as f:
            json.dump(state, f)
        print(bridge.run_once(cfg, TOKEN, writer))
        with open(os.path.join(game_dir, bridge.ORDERS_FILE)) as f:
            lines2 = f.read().split("\n")
        print("\n".join(lines2))
        checks.append(("taken orders are dropped, the open one stays, nothing is repeated",
                       lines2 == ["session 4711", "5 3 0 2", ""]))

        # Settings written by the game's settings page override the defaults
        with open(os.path.join(game_dir, bridge.GAME_CFG_FILE), "w") as f:
            f.write("# Written by the game\nenabled=1\nprovider=4\n"
                    "base_url=http://127.0.0.1:%d/game/v1\nmodel=model-from-game\n"
                    "api_key=  key-from-game \ninterval_seconds=30\nautostart=1\npython=pyw\n"
                    % server.server_port)
        game_cfg, _mtime = bridge.read_game_cfg(game_dir)
        cfg2 = {}
        base = dict(bridge.DEFAULTS, game_dir=game_dir)
        bridge.apply_game_cfg(cfg2, base, game_cfg)
        token2 = bridge.read_token(cfg2)
        state["last_seq"] = 5
        state["nations"][2]["directives"] = {"military": 2, "stance": 0, "target": 0, "armysize": 0}
        with open(os.path.join(game_dir, bridge.STATE_FILE), "w") as f:
            json.dump(state, f)
        print(bridge.run_once(cfg2, token2, bridge.OrderWriter(game_dir)))
        checks += [
            ("game settings: address", seen["path"] == "/game/v1/chat/completions"),
            ("game settings: model", seen["body"]["model"] == "model-from-game"),
            ("game settings: token, trimmed", seen["auth"] == "Bearer key-from-game"),
            ("game settings: interval", cfg2["interval_seconds"] == 30 and cfg2["enabled"] == 1),
        ]

    failed = [name for name, ok in checks if not ok]
    for name, ok in checks:
        print(("ok    " if ok else "FAIL  ") + name)
    sys.exit(1 if failed else 0)


if __name__ == "__main__":
    main()
