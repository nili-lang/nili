# tells the discord about a release, with what its notes say. NOTES=... TAG=v0.7.6 python3 announce.py, without DISCORD_NEWS
# it only prints it
import json, os, urllib.request

ROLE = "1586413460764364972"  # Release news
tag = os.environ["TAG"]
notes = os.environ["NOTES"].replace("\r\n", "\n").split("## Installing")[0].strip()
end = f"""Update it with the command you installed it with, or start here: <https://www.nili-lang.org/install>
Everything that changed: <https://github.com/nili-lang/nili/releases/tag/{tag}>
<@&{ROLE}>"""

# discord takes 2000 letters, what is too long stops after a whole line
room = 1900 - len(end) - len(tag)
if len(notes) > room:
    notes = notes[:room].rsplit("\n", 1)[0].rstrip()
    if notes.count("```") % 2:
        notes = notes[: notes.rindex("```")].rstrip()
    while notes.rsplit("\n", 1)[-1].startswith("#"):
        notes = notes.rpartition("\n")[0].rstrip()
    notes += "\n- and more"
text = f"# Nili {tag.lstrip('v')}\n{notes}\n\n{end}"
print(text)

if url := os.environ.get("DISCORD_NEWS"):
    body = json.dumps({"content": text, "flags": 4, "allowed_mentions": {"roles": [ROLE]}}).encode()
    headers = {"Content-Type": "application/json", "User-Agent": "DiscordBot (https://www.nili-lang.org, 1.0)"}
    urllib.request.urlopen(urllib.request.Request(url, body, headers), timeout=30)
