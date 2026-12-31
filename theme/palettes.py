"""Colour themes. Each one has two sets of 16 colours: one for windows and text, one for pictures and icons.

In the window set the numbers keep their jobs in every theme: 15 is the paper, 1 the ink, 0 plain text, 14 the
highlight, 7 the empty part of a bar, 8 quiet text. Dark themes simply use a dark paper and light inks.
hi = (background, text) of the chosen line in a list.
"""
VGA = ['000000', '0000AA', '00AA00', '00AAAA', 'AA0000', 'AA00AA', 'AA5500', 'AAAAAA',
       '555555', '5555FF', '55FF55', '55FFFF', 'FF5555', 'FF55FF', 'FFFF55', 'FFFFFF']


def rgb(h):
    return tuple(int(h[i:i + 2], 16) for i in (0, 2, 4))


def tint(dark, light, gamma=1.0):
    """The VGA colours squeezed onto one ramp, for single-colour screens."""
    d, l, out = rgb(dark), rgb(light), []
    for h in VGA:
        r, g, b = rgb(h)
        y = ((0.35 * r + 0.5 * g + 0.15 * b) / 255) ** gamma
        out.append('%02X%02X%02X' % tuple(round(a + (c - a) * y) for a, c in zip(d, l)))
    return out


THEMES = {
    'temple': dict(title='Temple', about='White paper, blue ink. The classic.', ui=VGA, pic=VGA, hi=('FFFF55', 'AA0000')),
    'babylon': dict(title='Babylon', about='Lapis blue, gold and brick red.', hi=('FFD873', '5A1408'),
        ui=['F4E9D0', 'E3B34B', '7FC98A', '66C2CC', 'FF8A66', 'C79BE0', 'D9965A', '3B4C80',
            'A9B4D0', 'B98F3C', 'A6E3A1', '14306E', 'FF6F59', 'D7A6F0', 'FFD873', '10224F'],
        pic=['070B1E', '17357F', '2E7D4F', '2F8F9D', '8E2B1C', '5B2A6B', 'B5732E', 'B9B09A',
             '4C5470', '3F68C9', '7CC98A', '74D3DB', 'C8553D', 'B97AC9', 'F0C75A', 'FFF4DC']),
    'clay': dict(title='Clay tablet', about='Warm and easy on the eyes.', hi=('F0C04A', '7A1A0C'),
        ui=['2B1A10', '7A3B1E', '4E7A2E', '2F7F7A', 'B3321C', '7B3F6B', '9C5A2A', 'D3BC94',
            '7D6547', 'A8683E', '8FBF5A', 'F7E3B8', 'D9583B', 'B56AA0', 'F0C04A', 'F6E8CC'],
        pic=['2A1810', '5A4A7A', '5E8A3A', '4F9A94', '9C2F1B', '8A4A6A', '9A5B2B', 'CDB894',
             '7A6650', '8A86B8', '9CC46A', '9AD0C8', 'D9714E', 'D08FB0', 'F2C85A', 'FFF6E2']),
    'night': dict(title='Night of Ur', about='Dark, for late evenings.', hi=('5B6BD6', 'FFFFFF'),
        ui=['E6E9F2', '8FB4FF', '7BD88F', '6CC7D9', 'FF7B8A', 'C6A0F6', 'E0A46C', '343A52',
            '9AA3BD', '5F7BC0', 'A5E8B0', '10131C', 'FF8E7A', 'E0B0FF', '5B6BD6', '171A26'],
        pic=['05060C', '12206A', '1F7A4A', '1F7F8F', '7A1F3A', '5A2A8A', '8A5A3A', '9AA0B5',
             '4A5068', '4F6BE0', '6FD08A', '7FDDE8', 'E0607A', 'C080E8', 'F2DC8A', 'F4F6FF']),
    'amber': dict(title='Amber', about='An old single-colour monitor.', hi=('FFB000', '1A0F00'),
        ui=['FFD27A', 'FFB000', 'FFC94D', 'E09A1A', 'FF9A2E', 'E0A030', 'CC8400', '4A3000',
            'C08C32', 'B87A08', 'FFE08A', '3A2400', 'FFA040', 'F0BC50', 'FFB000', '1A0F00'],
        pic=tint('140B00', 'FFC24A', 0.85)),
    'phosphor': dict(title='Green screen', about='Like a terminal from 1978.', hi=('33FF66', '001A08'),
        ui=['A8FFC0', '33FF66', '7DFF9A', '2FD98A', 'C8FF70', '5FE8B0', '8FD850', '0C4A1E',
            '4FB870', '22A848', 'B8FFC8', '003010', 'D8FF80', '80F0C0', '33FF66', '001A08'],
        pic=tint('001206', '5CFF86', 0.85)),
}
for _k, _t in THEMES.items():
    assert len(_t['ui']) == 16 and len(_t['pic']) == 16, _k
