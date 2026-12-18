import update_check as u


def test_block_line_has_definite_length_header():
    assert u.block_line(b"abc") == b"SYST:UPD:LOC:DATA #13abc\n"
    assert u.block_line(bytes(1024)).startswith(b"SYST:UPD:LOC:DATA #41024")


def test_chunks_cover_everything():
    data = bytes(range(256)) * 9
    parts = list(u.chunks(data, 1000))
    assert b"".join(parts) == data and [len(p) for p in parts] == [1000, 1000, 304]


def test_parse_ota():
    assert u.parse_ota("ota_1,PENDING,57") == {"slot": "ota_1", "state": "PENDING", "left": 57}


def test_log_lines_recognised():
    assert u.is_log("E (9471) esp_ota_ops: OTA image has invalid magic byte")
    assert u.is_log("updater: forced health-check failure")
    assert not u.is_log("1")
    assert not u.is_log('0,"No error"')


def test_begin_line_names_the_target():
    assert u.begin_line(100, "ab" * 32) == 'SYST:UPD:LOC:BEG 100,"%s"' % ("ab" * 32)
    assert u.begin_line(100, "ab" * 32, "AVR") == 'SYST:UPD:LOC:BEG 100,"%s",AVR' % ("ab" * 32)
