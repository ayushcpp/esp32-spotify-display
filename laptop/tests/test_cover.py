import colorsys

from PIL import Image, ImageDraw

from now_playing import cover
from now_playing.cover import (
    BACKGROUND_SIZE,
    BYTES_PER_PIXEL,
    COVER_SIZE,
    boost_for_screen,
    NEUTRAL_PALETTE,
    extract_palette,
    load_cover,
    make_background,
    placeholder_cover,
    rgb_to_565,
    to_rgb565,
)


def one_pixel(rgb: tuple[int, int, int]) -> bytes:
    return to_rgb565(Image.new("RGB", (1, 1), rgb))


def hue_of(rgb: tuple[int, int, int]) -> float:
    return colorsys.rgb_to_hsv(*(part / 255 for part in rgb))[0]


def two_halves(left: tuple[int, int, int], right: tuple[int, int, int]) -> Image.Image:
    image = Image.new("RGB", (100, 100), left)
    ImageDraw.Draw(image).rectangle([50, 0, 100, 100], fill=right)
    return image


def test_primary_colours_pack_into_the_right_bits():
    assert one_pixel((255, 0, 0)) == b"\xf8\x00"
    assert one_pixel((0, 255, 0)) == b"\x07\xe0"
    assert one_pixel((0, 0, 255)) == b"\x00\x1f"
    assert one_pixel((255, 255, 255)) == b"\xff\xff"


def test_placeholder_has_the_full_cover_size_and_neutral_colours():
    art = placeholder_cover()

    assert len(art.pixels) == COVER_SIZE * COVER_SIZE * BYTES_PER_PIXEL
    assert art.palette == tuple(rgb_to_565(colour) for colour in NEUTRAL_PALETTE)


def test_local_image_is_resized_to_the_cover_size(tmp_path):
    path = tmp_path / "cover.png"
    Image.new("RGB", (640, 640), (255, 0, 0)).save(path)

    art = load_cover(path.as_uri())

    assert len(art.pixels) == COVER_SIZE * COVER_SIZE * BYTES_PER_PIXEL
    assert art.pixels[:2] == b"\xf8\x00"


def test_unreadable_cover_falls_back_to_the_placeholder(tmp_path):
    missing = (tmp_path / "missing.png").as_uri()

    assert load_cover(missing) == placeholder_cover()


def test_unsupported_address_falls_back_to_the_placeholder():
    assert load_cover("ftp://example.com/cover.jpg") == placeholder_cover()


def test_empty_address_does_not_try_to_download(monkeypatch):
    def fail(url):
        raise AssertionError("should not download")

    monkeypatch.setattr(cover, "_download", fail)

    assert load_cover("") == placeholder_cover()


def test_cover_art_includes_a_background_of_the_right_size(tmp_path):
    path = tmp_path / "cover.png"
    Image.new("RGB", (640, 640), (255, 0, 0)).save(path)

    art = load_cover(path.as_uri())

    width, height = BACKGROUND_SIZE
    assert len(art.background) == width * height * BYTES_PER_PIXEL


def test_background_is_darker_than_the_cover():
    background = make_background(Image.new("RGB", (300, 300), (200, 200, 200)))

    assert background.size == BACKGROUND_SIZE
    assert max(background.getpixel((16, 20))) < 140


def test_background_is_blurred_across_a_sharp_edge():
    background = make_background(two_halves((0, 0, 0), (255, 255, 255)))

    middle = background.getpixel((BACKGROUND_SIZE[0] // 2, BACKGROUND_SIZE[1] // 2))
    left_edge = background.getpixel((0, BACKGROUND_SIZE[1] // 2))
    right_edge = background.getpixel((BACKGROUND_SIZE[0] - 1, BACKGROUND_SIZE[1] // 2))
    assert left_edge[0] < middle[0] < right_edge[0]


def test_boost_makes_a_pale_colour_more_saturated():
    pale_red = (200, 140, 140)

    boosted = boost_for_screen(two_halves(pale_red, (90, 90, 90))).getpixel((10, 50))

    def saturation(rgb):
        return colorsys.rgb_to_hsv(*(part / 255 for part in rgb))[1]

    assert saturation(boosted) > saturation(pale_red)
    assert abs(hue_of(boosted) - hue_of(pale_red)) < 0.02


def test_boost_leaves_grey_without_a_colour_cast():
    red, green, blue = boost_for_screen(Image.new("RGB", (10, 10), (128, 128, 128))).getpixel((5, 5))

    assert red == green == blue


def test_blue_and_pink_cover_gives_blue_and_pink():
    blue, pink = (40, 80, 230), (240, 90, 170)

    first, second = extract_palette(two_halves(blue, pink))

    found_hues = sorted([hue_of(first), hue_of(second)])
    expected_hues = sorted([hue_of(blue), hue_of(pink)])
    assert abs(found_hues[0] - expected_hues[0]) < 0.04
    assert abs(found_hues[1] - expected_hues[1]) < 0.04


def test_palette_colours_are_sent_bright():
    first, second = extract_palette(two_halves((20, 40, 110), (110, 40, 80)))

    assert max(first) == 255
    assert max(second) == 255


def test_black_and_white_cover_gives_the_neutral_palette():
    assert extract_palette(two_halves((0, 0, 0), (255, 255, 255))) == NEUTRAL_PALETTE


def test_single_colour_cover_still_gives_two_different_colours():
    first, second = extract_palette(Image.new("RGB", (100, 100), (220, 30, 30)))

    assert first != second
    assert abs(hue_of(first) - hue_of((220, 30, 30))) < 0.02


def test_small_bright_patch_beats_a_large_dull_area():
    image = Image.new("RGB", (100, 100), (70, 66, 62))
    ImageDraw.Draw(image).rectangle([0, 0, 30, 30], fill=(250, 200, 20))

    first, _ = extract_palette(image)

    assert abs(hue_of(first) - hue_of((250, 200, 20))) < 0.04
