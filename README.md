# Julia Clock

*A new Julia set every minute.*

<img src="screenshots/shot_emery_ocean.png" alt="Emery"> <img src="screenshots/shot_gabbro_ocean.png" alt="Gabbro">

The time sits at the top and the date at the bottom. The shape travels once around the Mandelbrot set in twelve hours.

A Pebble watchface (v1.0.0) for Pebble Time 2 (emery) and Pebble Round 2 (gabbro).

## Settings

- **Colour scheme** - Ocean, Fire or Violet.

## Building

Requires the [Pebble SDK](https://developer.repebble.com/sdk/).

```bash
pebble build
pebble install --emulator gabbro
```

## Release notes

### 1.0.0

First release.

## Status

- 1.0.0 (December 2026): first store release.
- Open: render time and battery use are not yet measured on a real watch (see the `render ... ms` log line; the emulator varies between 0.15 and 1.6 s).

## License

MIT, see [LICENSE](LICENSE).
