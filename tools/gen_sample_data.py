#!/usr/bin/env python3
"""Generates the Mastodon API responses served by turbotoot's offline demo.

The output in data/mock/ uses the real API entity format so that the same
parsers handle sample data and live servers.

Usage:
    tools/gen_sample_data.py
"""

import datetime
import json
import pathlib
import re

import gen_sample_art

ROOT = pathlib.Path(__file__).resolve().parent.parent
OUT = ROOT / "data" / "mock"
DOMAIN = "turbotoot.example"
MEDIA = "https://media.turbotoot.example"

# key: (id, username, domain or None for local accounts, display name, bot, note)
ACCOUNTS = {
    "sysop": ("1", "sysop", None, "SysOp", False, "Running this BBS since 1992."),
    "ada": ("2", "ada", None, "Ada L.", False, "Poet of numbers. Debugging since 1843."),
    "baud": ("3", "baud", None, "56k Handshake", False, "EEEEE kshhhh BONG BONG"),
    "turbotoot": ("4", "turbotoot", None, "turbotoot", True, "Tips and news about turbotoot."),
    "retro": ("101", "retro", "fosstodon.org", "Retro Computing", False, "Beige boxes forever."),
    "pascal": ("102", "pascal", "mastodon.social", "BEGIN Pascal END", False, "Strongly typed."),
    "kernel": ("103", "kernel", "linuxrocks.online", "Kernel Hacker", False, "Compiling..."),
    "dos": ("104", "dos", "retrocomp.social", "C:\\DOS\\RUN", False, "Bad command or file name."),
    "neko": ("105", "neko", "pixel.example", "Neko", False, "Cat. Boxes. Pixels."),
    "floppy": ("106", "floppy", "disk.example", "1.44 MB", False, "Please insert disk 2."),
    "ghost": ("107", "ghost", "arcade.example", "Insert Coin", False, "Waka waka."),
    "vga": ("108", "vga", "palette.example", "VGA Palette Bot", True, "16 colors, hourly."),
    "alien": ("109", "alien", "arcade.example", "Space Invader", False, "We come in peace."),
}

FOLLOWED = {"retro", "pascal", "kernel", "dos", "ada", "baud", "turbotoot", "neko", "vga"}


def mention(key):
    _, username, domain, *_ = ACCOUNTS[key]
    return (f'<span class="h-card" translate="no"><a href="https://{domain or DOMAIN}/@{username}" '
            f'class="u-url mention">@<span>{username}</span></a></span>')


def hashtag(name, domain=DOMAIN):
    return (f'<a href="https://{domain}/tags/{name.lower()}" class="mention hashtag" rel="tag">'
            f'#<span>{name}</span></a>')


def link(url, shown, hidden_prefix="https://", hidden_suffix=""):
    return (f'<a href="{url}" target="_blank" rel="nofollow noopener" translate="no">'
            f'<span class="invisible">{hidden_prefix}</span><span class="ellipsis">{shown}</span>'
            f'<span class="invisible">{hidden_suffix}</span></a>')


# Every status: key, author, UTC time, HTML content, (replies, boosts, favourites), extras.
STATUSES = [
    ("compiles", "retro", "2025-01-26 10:24", "<p>It compiles. Ship it.</p>", (7, 42, 108), {}),
    ("begin", "pascal", "2025-01-26 10:17", "<p>BEGIN // the social network<br />END.</p>",
     (19, 128, 256), {}),
    ("federated", "kernel", "2025-01-26 09:58",
     "<p>Just federated with another instance.<br />"
     "The network effect is real (and open source).</p>", (5, 56, 97), {}),
    ("textmode", "dos", "2025-01-26 09:41",
     "<p>turbotoot 0.1: now with 100% more text mode and 0% more enshittification.</p>",
     (33, 314, 512), {"favourited": True}),
    ("coffee_reply", "neko", "2025-01-26 09:35",
     f"<p>{mention('sysop')} that :coffee: looks perfect. Save me a cup!</p>", (0, 0, 3),
     {"reply_to": "morning"}),
    ("boxes", "neko", "2025-01-26 09:30",
     "<p>\u732b\u306f\u7bb1\u304c\u5927\u597d\u304d\u3002\u4eca\u65e5\u3082"
     "\u6bb5\u30dc\u30fc\u30eb\u306e\u4e2d\u3067\u304a\u663c\u5bdd\u4e2d :blobcat: "
     "\U0001F4E6</p>", (2, 12, 88), {"language": "ja"}),
    ("yellow", "vga", "2025-01-26 09:15",
     f"<p>Color of the hour: <strong>14</strong> \u2014 Yellow (#FFFF55). "
     f"{hashtag('vga', 'palette.example')} {hashtag('palette', 'palette.example')}</p>",
     (0, 3, 21), {}),
    ("killscreen", "ghost", "2025-01-26 09:02",
     "<p>The kill screen is half garbage characters. Still the best boss fight in arcade "
     "history. :blob_cool:</p>", (4, 9, 40), {"spoiler": "Spoilers: level 256"}),
    ("disks", "floppy", "2025-01-26 08:47",
     "<p>Found my old install disks in the attic. Disk 7 of 12 is, of course, unreadable. "
     ":floppy:</p>", (11, 23, 150),
     {"media": [("image", "A stack of beige 3.5 inch floppy disks labelled DISK 1 to DISK 12")]}),
    ("sunday", "alien", "2025-01-26 08:30", "<p>Important research, please boost for reach:</p>",
     (3, 44, 60), {"poll": [("Defrag the hard drive", 120), ("Re-read the TP 7 manual", 87),
                            ("Touch grass", 12), ("Play one more level", 201)]}),
    ("legacy", "ada", "2025-01-26 08:12",
     f"<p>Reminder that the first program was published in 1843. Your "
     f"{hashtag('LegacyCode')} is not that old. :blob_wink:</p>", (6, 31, 77), {}),
    ("manual", "retro", "2025-01-26 07:55",
     "<p>The complete Turbo Pascal 7 reference, scanned page by page: "
     + link("https://archive.example/details/turbo-pascal-7-programmers-reference-guide",
            "archive.example/details/turbo", hidden_suffix="-pascal-7-programmers-reference-guide")
     + f" {hashtag('retrocomputing', 'fosstodon.org')}</p>", (8, 65, 140), {"bookmarked": True}),
    ("486", "kernel", "2025-01-26 07:40",
     "<p>Things that still run on my 486:</p><ul><li>DOS 6.22</li><li>Turbo Pascal 7</li>"
     "<li>Linux 2.0 (barely)</li><li>My dreams</li></ul>", (14, 70, 201), {"reblogged": True}),
    ("handshake", "baud", "2025-01-26 07:21",
     "<p>ATDT 555-0199<br />CONNECT 56000<br />\u2026welcome back to the 90s.</p>", (1, 8, 33), {}),
    ("semicolons", "pascal", "2025-01-26 07:05",
     f"<p>{mention('retro')} said:</p><blockquote><p>Semicolons are separators, not "
     "terminators.</p></blockquote><p>And this is why we can&#39;t have nice things.</p>",
     (9, 12, 45), {}),
    ("dir", "dos", "2025-01-26 06:48",
     "<p>C:\\&gt; DIR /W<br />Volume in drive C is FEDIVERSE<br />42 file(s)  1,337 bytes "
     "free</p>", (2, 19, 66), {}),
    ("welcome", "turbotoot", "2025-01-26 06:30",
     "<p>Welcome to turbotoot! Press <strong>F1</strong> for help, <strong>F2</strong> to post "
     "and <strong>Ctrl+E</strong> to insert a custom emoji. :blob_smile:</p>", (0, 5, 64), {}),
    ("morning", "sysop", "2025-01-26 06:12",
     "<p>Morning sysop log: all nodes up, modem pool humming, coffee brewing. :coffee:</p>",
     (1, 1, 12), {}),
    ("emoji", "neko", "2025-01-26 05:55",
     "<p>Good morning fediverse! \u2600\ufe0f\U0001F408\u2615 How many emoji fit in a toot? "
     "\U0001F389\U0001F389\U0001F389</p>", (1, 2, 30), {}),
    ("hottake", "retro", "2025-01-26 05:30",
     "<p>Hot take: the best UI ever designed is a blue screen with a gray menu bar.</p>",
     (40, 200, 600), {"favourited": True, "bookmarked": True}),
    ("coin", "ghost", "2025-01-26 05:12", "<p>Insert coin to continue. 10\u2026 9\u2026 8\u2026</p>",
     (0, 3, 17), {}),
    ("blue", "vga", "2025-01-26 05:00",
     "<p>Color of the hour: <strong>1</strong> \u2014 Blue (#0000AA). The color of "
     "productivity.</p>", (0, 4, 19), {}),
    ("capacity", "floppy", "2025-01-26 04:41",
     "<p>Fun fact: a 1.44 MB floppy holds about 2,900 toots. Plenty.</p>", (3, 14, 51), {}),
    ("port", "kernel", "2025-01-26 04:20",
     "<p>Long post incoming. I spent the night porting a tiny text-mode Mastodon client to a "
     "machine with 640 KB of RAM. It mostly works: the timeline scrolls, the emoji picker "
     "renders half-block art in 16 glorious colors, and the only thing that crashes is me. "
     "Next step: getting TLS to fit in conventional memory. Wish me luck.</p>",
     (22, 88, 310), {}),
    ("peace", "alien", "2025-01-26 04:02",
     f"<p>{mention('sysop')} We come in peace. Take us to your leader. :rocket:</p>", (5, 17, 73),
     {}),
    ("engine", "ada", "2025-01-26 03:44",
     "<p>Note to self: the Analytical Engine never had a garbage collector and it was fine.</p>",
     (2, 9, 40), {}),
    ("writeln", "pascal", "2025-01-26 03:30",
     "<p><code>WRITELN(&#39;Hello, fediverse!&#39;);</code></p>", (3, 20, 70), {}),
    ("ver", "dos", "2025-01-26 03:10", "<p>Typing VER at the prompt still sparks joy.</p>",
     (1, 4, 22), {}),
    ("turbo", "retro", "2025-01-25 22:15",
     "<p>Who else remembers the turbo button? Pressing it made everything <em>slower</em>, for "
     "compatibility.</p>", (18, 77, 230), {}),
    ("download", "baud", "2025-01-25 21:00",
     "<p>Downloading a 2 MB file overnight was an act of faith.</p>", (4, 21, 90), {}),
    ("snack", "neko", "2025-01-25 20:30",
     "<p>\u4eca\u65e5\u306e\u304a\u3084\u3064 :cookie: :coffee:</p>", (0, 1, 15),
     {"language": "ja"}),
    ("highscore", "ghost", "2025-01-25 19:45",
     "<p>High score: 3,333,360. Perfect game. Fight me.</p>", (12, 9, 34), {}),
    ("rmrf", "kernel", "2025-01-25 18:00",
     "<p>Reminder: <code>rm -rf /</code> is not a valid way to free disk space.</p>",
     (7, 33, 99), {}),
    ("disk2", "floppy", "2025-01-25 17:30", "<p>Insert disk 2 and press any key to continue.</p>",
     (1, 5, 25), {}),
    ("magenta", "vga", "2025-01-25 17:00",
     "<p>Color of the hour: <strong>13</strong> \u2014 Light magenta (#FF55FF).</p>", (0, 2, 11),
     {}),
    ("wrapping", "ada", "2025-01-25 16:20",
     "<p>Hand-rolled my own text wrapping today. Counting columns, not bytes: "
     "\u4e2d\u6587 is two columns wide, combining accents (e\u0301) take zero. Unicode is "
     "fun!</p>", (3, 10, 42), {}),
    ("rules", "sysop", "2025-01-25 15:00",
     "<p>BBS rules: be excellent to each other, no warez, and please hang up when you are done "
     "so others can dial in.</p>", (2, 6, 30), {}),
    ("tip", "turbotoot", "2025-01-25 12:00",
     "<p>Tip: <strong>F5</strong> refreshes, <strong>F6</strong> cycles windows and "
     "<strong>Alt+1</strong>\u2026<strong>Alt+3</strong> jump straight to one.</p>",
     (0, 8, 40), {}),
    ("modemsong", "baud", "2025-01-25 10:30",
     "<p>The modem song, transcribed: EEEEEEEEEE kssshhhhh BONG BONG BONG dddddd.</p>",
     (6, 40, 130), {}),
]

# Boosts in the home timeline: (booster, boosted status key, UTC time).
BOOSTS = [
    ("dos", "killscreen", "2025-01-26 09:05"),
    ("ada", "486", "2025-01-26 08:20"),
]

# Notifications for @sysop: (type, account, status key or None, UTC time).
NOTIFICATIONS = [
    ("mention", "neko", "coffee_reply", "2025-01-26 09:35"),
    ("status", "pascal", "begin", "2025-01-26 10:17"),
    ("favourite", "kernel", "morning", "2025-01-26 07:00"),
    ("follow", "neko", None, "2025-01-26 06:50"),
    ("reblog", "ada", "morning", "2025-01-26 06:40"),
    ("favourite", "retro", "morning", "2025-01-26 06:30"),
    ("mention", "alien", "peace", "2025-01-26 04:02"),
    ("follow", "ghost", None, "2025-01-25 20:00"),
    ("favourite", "dos", "rules", "2025-01-25 16:00"),
    ("reblog", "baud", "rules", "2025-01-25 15:30"),
    ("follow", "vga", None, "2025-01-25 12:30"),
]


def timestamp(text):
    return datetime.datetime.strptime(text, "%Y-%m-%d %H:%M").replace(tzinfo=datetime.timezone.utc)


def rfc3339(text):
    return timestamp(text).strftime("%Y-%m-%dT%H:%M:%S.000Z")


def snowflake(text, sequence=0):
    """Mastodon ids are millisecond timestamps shifted left by 16 bits."""
    return str((int(timestamp(text).timestamp() * 1000) << 16) | sequence)


def account(key):
    id_, username, domain, display_name, bot, note = ACCOUNTS[key]
    host = domain or DOMAIN
    return {
        "id": id_,
        "username": username,
        "acct": f"{username}@{domain}" if domain else username,
        "display_name": display_name,
        "locked": False,
        "bot": bot,
        "created_at": "2022-11-01T00:00:00.000Z",
        "note": f"<p>{note}</p>",
        "url": f"https://{host}/@{username}",
        "avatar": f"{MEDIA}/avatars/{key}.png",
        "avatar_static": f"{MEDIA}/avatars/{key}.png",
        "followers_count": 100 + int(id_) * 7,
        "following_count": 50 + int(id_) * 3,
        "statuses_count": 1000 + int(id_) * 11,
        "emojis": [],
    }


def custom_emoji(shortcode, category):
    return {
        "shortcode": shortcode,
        "url": f"{MEDIA}/emoji/{shortcode}.png",
        "static_url": f"{MEDIA}/emoji/{shortcode}.png",
        "visible_in_picker": True,
        "category": category,
    }


def build_statuses():
    statuses = {}
    for key, author, time, content, (replies, boosts, favourites), extra in STATUSES:
        id_ = snowflake(time)
        host = ACCOUNTS[author][2] or DOMAIN
        username = ACCOUNTS[author][1]
        mentions = []
        for href, name in re.findall(r'href="https://([^/]+)/@(\w+)" class="u-url mention"', content):
            mention_key = next(k for k, a in ACCOUNTS.items() if a[1] == name)
            acct = account(mention_key)
            mentions.append({"id": acct["id"], "username": name, "acct": acct["acct"],
                             "url": acct["url"]})
        tags = [{"name": name.lower(), "url": url} for url, name in
                re.findall(r'href="([^"]+)" class="mention hashtag" rel="tag">#<span>(\w+)</span>',
                           content)]
        emojis = [custom_emoji(code, category)
                  for code, (category, _) in gen_sample_art.EMOJIS.items()
                  if f":{code}:" in content]
        status = {
            "id": id_,
            "created_at": rfc3339(time),
            "in_reply_to_id": None,
            "in_reply_to_account_id": None,
            "sensitive": "spoiler" in extra,
            "spoiler_text": extra.get("spoiler", ""),
            "visibility": "public",
            "language": extra.get("language", "en"),
            "uri": f"https://{host}/users/{username}/statuses/{id_}",
            "url": f"https://{host}/@{username}/{id_}",
            "replies_count": replies,
            "reblogs_count": boosts,
            "favourites_count": favourites,
            "favourited": extra.get("favourited", False),
            "reblogged": extra.get("reblogged", False),
            "muted": False,
            "bookmarked": extra.get("bookmarked", False),
            "content": content,
            "reblog": None,
            "account": account(author),
            "media_attachments": [
                {"id": f"{id_}{i}", "type": kind, "url": f"{MEDIA}/media/{key}-{i}.png",
                 "preview_url": f"{MEDIA}/media/{key}-{i}-small.png", "description": description}
                for i, (kind, description) in enumerate(extra.get("media", []))],
            "mentions": mentions,
            "tags": tags,
            "emojis": emojis,
            "card": None,
            "poll": None,
        }
        if "poll" in extra:
            options = extra["poll"]
            status["poll"] = {
                "id": f"{id_}0",
                "expires_at": rfc3339("2025-01-27 08:30"),
                "expired": False,
                "multiple": False,
                "votes_count": sum(votes for _, votes in options),
                "voters_count": sum(votes for _, votes in options),
                "voted": True,
                "own_votes": [1],
                "options": [{"title": title, "votes_count": votes} for title, votes in options],
                "emojis": [],
            }
        statuses[key] = status
    for key, *_, extra in STATUSES:
        if "reply_to" in extra:
            parent = statuses[extra["reply_to"]]
            statuses[key]["in_reply_to_id"] = parent["id"]
            statuses[key]["in_reply_to_account_id"] = parent["account"]["id"]
    return statuses


def newest_first(items):
    return sorted(items, key=lambda item: int(item["id"]), reverse=True)


def main():
    statuses = build_statuses()
    authors = {key: author for key, author, *_ in STATUSES}

    boosts = []
    for i, (booster, key, time) in enumerate(BOOSTS):
        id_ = snowflake(time, 1 + i)
        host = ACCOUNTS[booster][2] or DOMAIN
        boosts.append({**statuses[key], "id": id_, "created_at": rfc3339(time),
                       "uri": f"https://{host}/users/{ACCOUNTS[booster][1]}/statuses/{id_}/activity",
                       "url": None, "content": "", "spoiler_text": "", "sensitive": False,
                       "replies_count": 0, "reblogs_count": 0, "favourites_count": 0,
                       "media_attachments": [], "mentions": [], "tags": [], "emojis": [],
                       "poll": None, "account": account(booster), "reblog": statuses[key]})

    home = [s for key, s in statuses.items() if authors[key] in FOLLOWED | {"sysop"}] + boosts
    local = [s for key, s in statuses.items() if ACCOUNTS[authors[key]][2] is None]
    federated = list(statuses.values())

    notifications = [
        {"id": snowflake(time, 7), "type": kind, "created_at": rfc3339(time),
         "account": account(who), "status": statuses[key] if key else None}
        for kind, who, key, time in NOTIFICATIONS]

    emojis = [custom_emoji(code, category) for code, (category, _) in gen_sample_art.EMOJIS.items()]
    emojis.append({**custom_emoji("blobcat", "Blobs"), "shortcode": "blobcat_hidden",
                   "visible_in_picker": False})

    instance = {
        "domain": DOMAIN,
        "title": "turbotoot BBS",
        "version": "4.3.0 (offline demo)",
        "source_url": "https://github.com/mastodon/mastodon",
        "description": "A make-believe instance bundled with turbotoot for offline use.",
        "configuration": {"statuses": {"max_characters": 500, "max_media_attachments": 4,
                                       "characters_reserved_per_url": 23}},
    }

    files = {
        "instance.json": instance,
        "account.json": account("sysop"),
        "home.json": newest_first(home),
        "local.json": newest_first(local),
        "federated.json": newest_first(federated),
        "notifications.json": newest_first(notifications),
        "custom_emojis.json": emojis,
    }
    OUT.mkdir(parents=True, exist_ok=True)
    for name, data in files.items():
        (OUT / name).write_text(json.dumps(data, indent=1, ensure_ascii=False) + "\n",
                                encoding="utf-8")
    print(f"wrote {len(files)} files: {len(home)} home, {len(local)} local, "
          f"{len(federated)} federated, {len(notifications)} notifications, {len(emojis)} emojis")


if __name__ == "__main__":
    main()
