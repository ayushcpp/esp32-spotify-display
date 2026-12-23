from now_playing.protocol import BAND_COUNT, MAX_LEVEL
from now_playing.visualizer import SilenceFilter, scale_levels

SILENT = bytes(BAND_COUNT)
LOUD = bytes([MAX_LEVEL]) * BAND_COUNT


def test_scaling_maps_the_full_cava_range_onto_the_board_range():
    assert scale_levels(bytes([0, 255])) == bytes([0, MAX_LEVEL])


def test_scaling_keeps_the_number_of_bands():
    assert len(scale_levels(bytes(range(BAND_COUNT)))) == BAND_COUNT


def test_silence_is_held_back_before_any_sound():
    assert SilenceFilter(tail_frames=3).should_send(SILENT) is False


def test_sound_is_always_sent():
    silence = SilenceFilter(tail_frames=3)

    assert all(silence.should_send(LOUD) for _ in range(10))


def test_a_short_silent_tail_follows_sound_then_stops():
    silence = SilenceFilter(tail_frames=3)
    silence.should_send(LOUD)

    sent = [silence.should_send(SILENT) for _ in range(5)]

    assert sent == [True, True, True, False, False]


def test_new_sound_restarts_the_tail():
    silence = SilenceFilter(tail_frames=2)
    silence.should_send(LOUD)
    for _ in range(4):
        silence.should_send(SILENT)

    silence.should_send(LOUD)

    assert silence.should_send(SILENT) is True
