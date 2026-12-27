# VPN Test for the Sensus

Finds out whether a WireGuard tunnel can work in an app on a Volvo Sensus head unit. It is **not a VPN yet**, and it has not run in a car.

1. Install it, open it with the car online, and tap **Start the test**. It takes about a minute.
2. Note or photograph the results.
3. Go to another app for two minutes, and come back.
4. For the log, put an empty folder `VpnTest-logs` on a USB stick and leave the stick in for a minute with the app open.

It sends a few small packets to two public servers, `stun.l.google.com` and `stun.cloudflare.com`, only after the tap. They see the car's internet address, which is neither shown nor logged.

| Part | Why it matters |
|---|---|
| Encrypting | how fast a tunnel could be at most |
| Agreeing on keys | WireGuard does it every two minutes |
| UDP to a high port, to another server | WireGuard is only UDP; also shows which permission the unit wants |
| Big packets | WireGuard's are up to 1452 bytes |
| After 25 s of silence | whether the way back stays open |
| Lost packets | how good the connection is |

Build: `VPN_PART=<Gracenote part> python build.py car <XX>` (needs `pip install ziglang`). Tests: `tests/test_vpn.py`, `tests/emulate.py`.

Made from Weather for Sensus by aaayd, PolyForm Noncommercial 1.0.0, see `LICENSE.md` and `THIRD-PARTY.md`.
Required Notice: Copyright (c) 2026 aaayd (https://github.com/aaayd)
