from now_playing.player import Track
import pytest

from now_playing.protocol import (
    BAND_COUNT,
    MAX_LEVEL,
    MAX_TEXT_LENGTH,
    encode_background,
    encode_cover,
    encode_idle,
    encode_levels,
    encode_palette,
    encode_status,
    parse_command,
    to_display_text,
)


def make_track(**overrides) -> Track:
    values = {
        "status": "Playing",
        "position_s": 83,
        "length_s": 200,
        "is_shuffle_on": False,
        "repeat": "None",
        "art_url": "",
        "artist": "The Weeknd",
        "title": "Blinding Lights",
    }
    return Track(**(values | overrides))


def test_status_line_has_eight_tab_separated_fields():
    expected = b"S\tPlaying\t83\t200\t0\tNone\tBlinding Lights\tThe Weeknd\n"

    assert encode_status(make_track()) == expected


def test_status_line_carries_shuffle_and_repeat():
    message = encode_status(make_track(is_shuffle_on=True, repeat="Track"))

    assert message.split(b"\t")[4:6] == [b"1", b"Track"]


def test_status_line_survives_tabs_and_newlines_in_the_title():
    message = encode_status(make_track(title="Line one\nLine\ttwo"))

    assert message.count(b"\t") == 7
    assert message.count(b"\n") == 1


def test_accents_are_removed():
    assert to_display_text("Beyoncé – Déjà Vu") == "Beyonce ? Deja Vu"


def test_other_scripts_become_question_marks():
    assert to_display_text("तुम ही हो") == "??? ?? ??"


def test_long_text_is_cut():
    assert len(to_display_text("x" * 500)) == MAX_TEXT_LENGTH


def test_idle_message():
    assert encode_idle() == b"I\n"


def test_cover_message_is_header_then_pixels():
    assert encode_cover(b"\x12\x34", size=1) == b"C\t1\t1\n\x12\x34"


def test_background_message_is_header_then_pixels():
    assert encode_background(b"\x12\x34", size=(1, 1)) == b"B\t1\t1\n\x12\x34"


def test_palette_message_is_two_four_digit_hex_colours():
    assert encode_palette((0x001F, 0xF81F)) == b"P\t001f\tf81f\n"


def test_levels_message_has_one_printable_character_per_band():
    message = encode_levels(bytes(range(BAND_COUNT)))

    assert message[:2] == b"V\t" and message[-1:] == b"\n"
    body = message[2:-1]
    assert len(body) == BAND_COUNT
    assert body[0:1] == b"0"
    assert b"\t" not in body and b"\n" not in body


def test_levels_above_the_maximum_are_capped():
    message = encode_levels(bytes([255]) * BAND_COUNT)

    assert set(message[2:-1]) == {ord("0") + MAX_LEVEL}


def test_levels_with_the_wrong_number_of_bands_are_rejected():
    with pytest.raises(ValueError):
        encode_levels(bytes(BAND_COUNT - 1))


@pytest.mark.parametrize("command", ["play-pause", "next", "previous"])
def test_known_commands_from_the_board_are_accepted(command):
    assert parse_command(f"KEY {command}") == command


@pytest.mark.parametrize(
    "line", ["KEY stop", "KEY next; rm -rf ~", "KEY", "next", "READY", "INFO KEY next", ""]
)
def test_anything_else_from_the_board_is_not_a_command(line):
    assert parse_command(line) is None
