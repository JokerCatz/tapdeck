# boardprobe

A throwaway firmware for finding out what an unknown board really does, so the board catalog (`docs/boards`) does not rest on guesses.
Not part of the product. It prints:

1. every GPIO read with a pull-up and with a pull-down (a pin that cannot follow both is wired to something on the board),
2. which GPIO changes level when you press a button (watch BOOT),
3. a WS2812 test: red, green, blue, off on candidate GPIOs one after another; tell which one lights up.

Supports the ESP32-C3 and ESP32-S3. Build it with `idf.py` inside this folder (set the target first); the output folder `build/` is git-ignored.
