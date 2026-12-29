"""The eight recordings from freesound.org, with the licences read from their pages on 29 December 2026."""
CC0 = {"licence": "CC0 1.0", "licence_url": "https://creativecommons.org/publicdomain/zero/1.0/"}
BY = {"licence": "CC BY 4.0", "licence_url": "https://creativecommons.org/licenses/by/4.0/"}
NC = {"licence": "CC BY-NC 4.0", "licence_url": "https://creativecommons.org/licenses/by-nc/4.0/"}


def entry(title, author, path, licence, playable=True):
    return {"title": title, "author": author, "url": f"https://freesound.org/people/{path}/", **licence, "playable": playable}


SOUNDS = {
    "888506": entry("107 jingle bells", "josefpres", "josefpres/sounds/888506", CC0),
    "888523": entry("Level Clear 2", "CAT-FOX_ALEX", "CAT-FOX_ALEX/sounds/888523", CC0),
    "164482": entry("Cricket 1.wav", "deleted_user_2104797", "deleted_user_2104797/sounds/164482", CC0),
    "221528": entry("Glass Break", "unfa", "unfa/sounds/221528", CC0),
    "101166": entry("powerbelch2.wav", "plingativator", "plingativator/sounds/101166", BY),
    "558999": entry("F# phrase on Native American Flute", "skylarjulian", "skylarjulian/sounds/558999", CC0),
    "678632": entry("KICK 9 C.wav", "Music128bar", "music128bar/sounds/678632", BY),
    "887846": entry("Jumpscare (Harrowing)", "SilverIllusionist", "SilverIllusionist/sounds/887846", NC, playable=False),
}
