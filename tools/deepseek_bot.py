#!/usr/bin/env python3
"""Let DeepSeek autonomously play Pocket Farm on the M5Stack StopWatch via USB Serial!

Usage:
    export DEEPSEEK_API_KEY="sk-..."
    python tools/deepseek_bot.py --port /dev/cu.usbmodem11401

Optional flags:
    --base-url https://api.deepseek.com   (OpenAI-compatible endpoint)
    --model    deepseek-chat
    --interval 2.5                        (seconds between decisions)
    --steps    20                         (0 = run forever until Ctrl+C)
"""
import argparse
import json
import os
import sys
import time
import urllib.request

try:
    import serial
except ImportError:
    print("Missing pyserial. Run inside ESP-IDF python environment or pip install pyserial.", file=sys.stderr)
    sys.exit(1)

SYSTEM_PROMPT = """You are playing a cozy Stardew-style farming game on an M5Stack StopWatch.
You receive a JSON state snapshot each turn and must output ONLY ONE JSON object:
{"cmd": "<command>", "label": "<short uppercase <=10 chars>", "reason": "<brief Chinese explanation>"}

Available commands:
- CMD HARVEST x y   (harvest ripe crop from state.ripe)
- CMD WATER x y     (water dry soil from state.dry; requires water>0 and energy>=2)
- CMD PLANT x y     (plant selected seed on state.empty_tilled; check state.seeds[state.sel]>0)
- CMD HOE x y       (till raw soil from state.raw; requires energy>=4)
- CMD SEED idx      (select crop seed: 0=PARSNIP 20g/35g, 1=CAULI 50g/95g, 2=BERRY 80g/140g)
- CMD REFILL        (refill watering can at pond)
- CMD SELL          (sell basket crops + eggs at shipping bin; egg sells 50g!)
- CMD BUY           (buy 4 packs of selected seed at seed crate)
- CMD PET idx       (pet unpetted chicken id from state.unpetted [id,x,y] for hearts!)
- CMD EGG idx       (pick up ground egg id from state.egg_pos [id,x,y])
- CMD ENTER         (enter cozy farmhouse)
- CMD EXIT          (exit farmhouse to yard)
- CMD SLEEP         (sleep and advance to next morning)

Play smartly: pick up eggs & pet chickens first, harvest ripe crops, water dry crops, refill water when 0,
plant seeds if empty tilled soil exists, buy seeds when low, sell when basket+eggs > 0, and sleep when energy < 8 or time >= 22:00.
Respond with JSON only, no markdown fences."""


def query_deepseek(base_url: str, api_key: str, model: str, state: dict) -> dict:
    url = base_url.rstrip("/") + "/chat/completions"
    payload = json.dumps({
        "model": model,
        "temperature": 0.2,
        "response_format": {"type": "json_object"},
        "messages": [
            {"role": "system", "content": SYSTEM_PROMPT},
            {"role": "user", "content": json.dumps(state, ensure_ascii=False)},
        ],
    }).encode("utf-8")
    req = urllib.request.Request(
        url,
        data=payload,
        headers={
            "Content-Type": "application/json",
            "Authorization": f"Bearer {api_key}",
        },
        method="POST",
    )
    with urllib.request.urlopen(req, timeout=20) as resp:
        body = json.loads(resp.read().decode("utf-8"))
    content = body["choices"][0]["message"]["content"]
    return json.loads(content)


def read_state(ser) -> dict | None:
    ser.reset_input_buffer()
    ser.write(b"STATE\n")
    ser.flush()
    t0 = time.time()
    while time.time() - t0 < 2.0:
        line = ser.readline().decode("utf-8", errors="ignore").strip()
        if line.startswith("AI_STATE "):
            return json.loads(line[len("AI_STATE "):])
    return None


def send_cmd(ser, cmd: str, label: str = ""):
    if label:
        safe = "".join(c for c in label.upper() if c.isalnum() or c in " +-")[:10]
        if safe:
            ser.write(f"AI {safe}\n".encode("ascii", errors="ignore"))
    ser.write((cmd.strip() + "\n").encode("ascii", errors="ignore"))
    ser.flush()


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--port", default="/dev/cu.usbmodem11401")
    ap.add_argument("--base-url", default="https://api.deepseek.com")
    ap.add_argument("--model", default="deepseek-chat")
    ap.add_argument("--interval", type=float, default=2.8)
    ap.add_argument("--steps", type=int, default=0)
    args = ap.parse_args()

    api_key = os.environ.get("DEEPSEEK_API_KEY", "").strip()
    if not api_key:
        print("请先设置环境变量 DEEPSEEK_API_KEY，例如: export DEEPSEEK_API_KEY=\"sk-...\"", file=sys.stderr)
        sys.exit(1)

    ser = serial.Serial()
    ser.port = args.port
    ser.baudrate = 115200
    ser.timeout = 0.5
    ser.dtr = False
    ser.rts = False
    ser.open()

    print(f"Connected to {args.port} — DeepSeek ({args.model}) is now tending the farm!")
    step = 0
    try:
        while args.steps == 0 or step < args.steps:
            state = read_state(ser)
            if state is None:
                print("[warn] STATE timeout, retrying...")
                time.sleep(1.0)
                continue
            decision = query_deepseek(args.base_url, api_key, args.model, state)
            cmd = str(decision.get("cmd", "")).strip()
            label = str(decision.get("label", ""))
            reason = str(decision.get("reason", ""))
            print(f"[{step + 1}] Day {state['day']} {state['time']} G={state['gold']} E={state['energy']} -> {cmd} ({reason})")
            if cmd.startswith("CMD "):
                send_cmd(ser, cmd, label)
            step += 1
            time.sleep(args.interval)
    except KeyboardInterrupt:
        print("\nStopped.")
    finally:
        ser.close()


if __name__ == "__main__":
    main()
