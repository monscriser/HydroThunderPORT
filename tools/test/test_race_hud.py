import unittest

from PIL import Image, ImageDraw

from race_hud import advancing, race_hud


def frame(clock_shift=0, position=True):
    image = Image.new("RGB", (960, 540))
    draw = ImageDraw.Draw(image)
    yellow = (245, 172, 16)
    draw.rectangle((181 + clock_shift, 63, 205 + clock_shift, 79), fill=yellow)
    if position:
        draw.rectangle((805, 64, 836, 81), fill=yellow)
    return image


class RaceHudTests(unittest.TestCase):
    def test_accepts_clock_change_with_position_still_visible(self):
        self.assertTrue(advancing(race_hud(frame()), race_hud(frame(clock_shift=5))))

    def test_rejects_frozen_clock_and_yellow_text_without_position(self):
        current = race_hud(frame())
        self.assertIsNotNone(current)
        self.assertFalse(advancing(current, current))
        self.assertIsNone(race_hud(frame(position=False)))

    def test_rejects_unvalidated_viewport_size(self):
        with self.assertRaises(ValueError):
            race_hud(Image.new("RGB", (1280, 720)))


if __name__ == "__main__":
    unittest.main()
