from now_playing.player import Track, parse_metadata


def test_parses_a_full_line():
    line = (
        "Playing\t83500000\t200040000\ttrue\tPlaylist\t"
        "https://i.scdn.co/image/abc\t"
        "The Weeknd\tBlinding Lights\n"
    )

    assert parse_metadata(line) == Track(
        status="Playing",
        position_s=83,
        length_s=200,
        is_shuffle_on=True,
        repeat="Playlist",
        art_url="https://i.scdn.co/image/abc",
        artist="The Weeknd",
        title="Blinding Lights",
    )


def test_keeps_a_tab_inside_the_title():
    track = parse_metadata("Paused\t0\t0\tfalse\tNone\t\tArtist\tPart 1\tPart 2\n")

    assert track is not None
    assert track.title == "Part 1\tPart 2"


def test_missing_numbers_become_zero():
    track = parse_metadata("Playing\t\t\tfalse\tNone\t\tArtist\tSong\n")

    assert track is not None
    assert (track.position_s, track.length_s) == (0, 0)


def test_shuffle_is_off_unless_the_player_says_true():
    track = parse_metadata("Playing\t0\t0\t\t\t\tArtist\tSong\n")

    assert track is not None
    assert track.is_shuffle_on is False


def test_rejects_output_without_a_title():
    assert parse_metadata("Stopped\t0\t0\tfalse\tNone\t\t\t\n") is None


def test_rejects_output_with_too_few_fields():
    assert parse_metadata("No players found\n") is None


def test_song_key_ignores_position_and_status():
    playing = parse_metadata("Playing\t1000000\t9000000\tfalse\tNone\turl\tArtist\tSong\n")
    paused = parse_metadata("Paused\t5000000\t9000000\ttrue\tTrack\turl\tArtist\tSong\n")

    assert playing is not None and paused is not None
    assert playing.song_key == paused.song_key
