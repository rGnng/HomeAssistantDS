"""Extract the first dashboard page only. Pipe stdout into a private dashboard.json file."""
import argparse
from html.parser import HTMLParser
import json
import re
import sys
from urllib.request import urlopen


class Form(HTMLParser):
    def __init__(self):
        super().__init__()
        self.fields = {}

    def handle_starttag(self, tag, attrs):
        a = dict(attrs)
        key = a.get("name", "")
        if tag != "input" or not re.fullmatch(r"pagecount|[tenxy]\d+|m\d+[chdfa]", key):
            return
        if a.get("type") == "checkbox" and "checked" not in a:
            return
        self.fields[key] = a.get("value", "").strip()


def extract(html):
    form = Form()
    form.feed(html)
    f = form.fields
    count = int(f.get("pagecount", "0"))
    if not 1 <= count <= 12:
        raise ValueError("Expected an M5 Home Control setup page")
    pages = []
    for p in range(1):
        page = {"title": f[f"t{p}"] or f"PAGE{p+1}", "slots": []}
        for i in range(p*8, (p+1)*8):
            entity = f[f"e{i}"]
            if entity and not re.fullmatch(r"[a-z0-9_]+\.[a-z0-9_]+", entity):
                raise ValueError(f"Invalid entity in slot {i+1}")
            slot = {"id": entity, "name": f[f"n{i}"]} if entity else None
            if entity.startswith("climate."):
                modes = dict(c="cool", h="heat", d="dry", f="fan_only", a="auto")
                slot["modes"] = [v for k, v in modes.items() if f"m{i}{k}" in f]
                if f.get(f"x{i}"):
                    slot["aux"] = f[f"x{i}"]
                    slot["aux_name"] = f.get(f"y{i}", "")
            page["slots"].append(slot)
        pages.append(page)
    return {"pages": pages}


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("url")
    args = parser.parse_args()
    with urlopen(args.url, timeout=15) as response:
        json.dump(extract(response.read().decode("utf-8")), sys.stdout, ensure_ascii=False, indent=2)
        print()
