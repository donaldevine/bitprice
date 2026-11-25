# Bitprice

![Bitprice](docs/screenshot.png)

Bitprice shows the live **Bitcoin (BTC)** and **Bitcoin Blake2b (XBT)** prices side by side in your local currency, following your Omarchy theme, window rounding, and language live.

## Data sources

- **BTC**: Live spot and 24-hour stats from Coinbase (`api.exchange.coinbase.com` for USD/EUR/GBP, `api.coinbase.com` spot for all other currencies).
- **XBT (Bitcoin Blake2b)**: Live price, 24-hour range, bid/ask, and 24-hour volume from [`https://xbt.live/api/price`](https://xbt.live/api/price), converted into your selected local currency via live USD exchange rates when viewing non-USD currencies.

Auto-refresh runs every 15 seconds while the window is active and pauses automatically while the window is inactive.

## Keyboard shortcuts

| Keys | Action |
| --- | --- |
| `Space` / `R` | Refresh prices |
| `C` | Choose currency |
| `[` / `]` | Previous or next currency |
| `P` | Pause or resume live updates |
| `?` | Show or hide the shortcuts |
| `Q` | Quit |

## Build, test, and install

```bash
./bin/build
./bin/test
cmake --install build --prefix ~/.local
```

Once installed into `~/.local`, **Bitprice** appears in the Omarchy app launcher (`Super + Space`).
