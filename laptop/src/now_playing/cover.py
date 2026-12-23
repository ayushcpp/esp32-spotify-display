"""Downloads album covers and prepares them for the screen.

A cover becomes three things, all in the screen's pixel format: the picture
itself, a small blurred and darkened copy that the board stretches into a
background, and the two colours that stand out, used to tint the visualizer.
"""

import colorsys
import io
import logging
import urllib.error
import urllib.request
from dataclasses import dataclass
from functools import lru_cache
from urllib.parse import urlparse

from PIL import Image, ImageEnhance, ImageFilter, ImageOps, UnidentifiedImageError

logger = logging.getLogger(__name__)

Rgb = tuple[int, int, int]

COVER_SIZE = 92
BYTES_PER_PIXEL = 2
DOWNLOAD_TIMEOUT_S = 5
MAX_DOWNLOAD_BYTES = 5 * 1024 * 1024
ALLOWED_SCHEMES = {"https", "http", "file"}
PLACEHOLDER_RGB: Rgb = (40, 40, 40)
CACHED_COVERS = 32

# The background: the cover cropped to the screen's shape, softened a little
# and darkened so white text stays readable on top of it. It is sent at half
# size, which the light blur hides, because that takes a quarter of the time.
SCREEN_SIZE = (128, 160)
BACKGROUND_SIZE = (64, 80)
BACKGROUND_BLUR_RADIUS = 1.0
BACKGROUND_BRIGHTNESS = 0.60

# This small TFT shows colours paler and flatter than a laptop screen does,
# so every picture is made more vivid before it is sent. 1.0 means unchanged.
SCREEN_SATURATION_BOOST = 1.4
SCREEN_CONTRAST_BOOST = 1.15

# Picking the visualizer's colours.
PALETTE_SAMPLE_SIZE = 48
PALETTE_CANDIDATES = 8
# Below this, a colour is too grey or too dark to count as a colour.
MIN_VIVIDNESS = 0.18
# Hue runs round a circle from 0 to 1; a tenth of it separates, say, blue from purple.
MIN_HUE_GAP = 0.10
# Used to invent a second colour when a cover really has only one.
SINGLE_COLOUR_HUE_SHIFT = 0.12
# The screen dims these colours a lot, so they are sent bright and saturated.
PALETTE_BRIGHTNESS = 1.0
PALETTE_MIN_SATURATION = 0.55
# For black-and-white covers: a soft white and a cool grey.
NEUTRAL_PALETTE: tuple[Rgb, Rgb] = ((235, 235, 235), (120, 130, 160))


@dataclass(frozen=True)
class CoverArt:
    pixels: bytes
    """The picture, COVER_SIZE x COVER_SIZE, 2 bytes per pixel."""
    background: bytes
    """The blurred copy, BACKGROUND_SIZE, 2 bytes per pixel."""
    palette: tuple[int, int]
    """The cover's two standout colours in the screen's 16-bit format."""


def rgb_to_565(rgb: Rgb) -> int:
    """Packs a colour into 16 bits: 5 bits red, 6 green, 5 blue."""
    red, green, blue = rgb
    return (red >> 3) << 11 | (green >> 2) << 5 | (blue >> 3)


def to_rgb565(image: Image.Image) -> bytes:
    """Converts an image to 2 bytes per pixel, high byte first.

    That byte order is the one the ESP32 program expects.
    """
    rgb = image.convert("RGB").tobytes()
    packed = bytearray(len(rgb) // 3 * BYTES_PER_PIXEL)

    for pixel in range(len(rgb) // 3):
        value = rgb_to_565(tuple(rgb[pixel * 3 : pixel * 3 + 3]))
        packed[pixel * 2] = value >> 8
        packed[pixel * 2 + 1] = value & 0xFF

    return bytes(packed)


def _hue_gap(first: float, second: float) -> float:
    """Distance between two hues going the short way round the circle."""
    gap = abs(first - second)
    return min(gap, 1.0 - gap)


def _brighten(hue: float, saturation: float) -> Rgb:
    red, green, blue = colorsys.hsv_to_rgb(
        hue, max(saturation, PALETTE_MIN_SATURATION), PALETTE_BRIGHTNESS
    )
    return (round(red * 255), round(green * 255), round(blue * 255))


def extract_palette(image: Image.Image) -> tuple[Rgb, Rgb]:
    """Finds the two colours that stand out most in an image.

    The picture is reduced to a handful of colours. Each is scored by how
    vivid it is and how much of the picture it covers. The winner is the
    first colour; the second is the best-scoring one with a clearly
    different hue, so a blue-and-pink cover gives blue and pink rather than
    two blues.
    """
    small = image.convert("RGB").resize((PALETTE_SAMPLE_SIZE, PALETTE_SAMPLE_SIZE))
    reduced = small.quantize(colors=PALETTE_CANDIDATES)
    palette = reduced.getpalette() or []
    total_pixels = PALETTE_SAMPLE_SIZE * PALETTE_SAMPLE_SIZE

    candidates: list[tuple[float, float, float]] = []  # (score, hue, saturation)
    for count, index in reduced.getcolors() or []:
        red, green, blue = palette[index * 3 : index * 3 + 3]
        hue, saturation, brightness = colorsys.rgb_to_hsv(red / 255, green / 255, blue / 255)
        vividness = saturation * brightness
        if vividness >= MIN_VIVIDNESS:
            # The square root stops a huge dull area from beating a small bright one.
            candidates.append((vividness * (count / total_pixels) ** 0.5, hue, saturation))

    if not candidates:
        return NEUTRAL_PALETTE

    candidates.sort(reverse=True)
    _, first_hue, first_saturation = candidates[0]
    first = _brighten(first_hue, first_saturation)

    for _, hue, saturation in candidates[1:]:
        if _hue_gap(hue, first_hue) >= MIN_HUE_GAP:
            return (first, _brighten(hue, saturation))

    shifted_hue = (first_hue + SINGLE_COLOUR_HUE_SHIFT) % 1.0
    return (first, _brighten(shifted_hue, first_saturation))


def boost_for_screen(image: Image.Image) -> Image.Image:
    """Makes a picture more vivid, to make up for the TFT's pale colours."""
    saturated = ImageEnhance.Color(image).enhance(SCREEN_SATURATION_BOOST)
    return ImageEnhance.Contrast(saturated).enhance(SCREEN_CONTRAST_BOOST)


def make_background(image: Image.Image) -> Image.Image:
    """A soft, dark version of the cover, cropped to the screen's tall shape."""
    screen_shaped = ImageOps.fit(image.convert("RGB"), SCREEN_SIZE, Image.Resampling.LANCZOS)
    blurred = screen_shaped.filter(ImageFilter.GaussianBlur(BACKGROUND_BLUR_RADIUS))
    small = boost_for_screen(blurred.resize(BACKGROUND_SIZE, Image.Resampling.LANCZOS))
    return ImageEnhance.Brightness(small).enhance(BACKGROUND_BRIGHTNESS)


def _to_cover_art(image: Image.Image) -> CoverArt:
    resized = image.convert("RGB").resize((COVER_SIZE, COVER_SIZE), Image.Resampling.LANCZOS)
    first, second = extract_palette(resized)
    return CoverArt(
        pixels=to_rgb565(boost_for_screen(resized)),
        background=to_rgb565(make_background(image)),
        palette=(rgb_to_565(first), rgb_to_565(second)),
    )


def placeholder_cover() -> CoverArt:
    """A plain dark square, used when a song has no cover we can load."""
    art = _to_cover_art(Image.new("RGB", (COVER_SIZE, COVER_SIZE), PLACEHOLDER_RGB))
    first, second = NEUTRAL_PALETTE
    return CoverArt(art.pixels, art.background, (rgb_to_565(first), rgb_to_565(second)))


def _download(url: str) -> bytes:
    if urlparse(url).scheme not in ALLOWED_SCHEMES:
        raise ValueError(f"unsupported cover address: {url!r}")

    with urllib.request.urlopen(url, timeout=DOWNLOAD_TIMEOUT_S) as response:  # noqa: S310
        data = response.read(MAX_DOWNLOAD_BYTES + 1)
    if len(data) > MAX_DOWNLOAD_BYTES:
        raise ValueError("cover image is too large")
    return data


@lru_cache(maxsize=CACHED_COVERS)
def _load_cover_cached(url: str) -> CoverArt:
    with Image.open(io.BytesIO(_download(url))) as image:
        return _to_cover_art(image)


def load_cover(url: str) -> CoverArt:
    """Returns the cover at `url`, or the placeholder if it cannot be loaded."""
    if not url:
        return placeholder_cover()
    try:
        return _load_cover_cached(url)
    except (OSError, ValueError, urllib.error.URLError, UnidentifiedImageError) as error:
        logger.warning("Could not load cover %s: %s", url, error)
        return placeholder_cover()
