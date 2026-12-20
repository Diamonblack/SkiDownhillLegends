"""Inspect the official Bormio calendar and candidate venue documents. Never change gates."""
from pathlib import Path
import argparse
import html
import json
import re
import subprocess
from urllib.request import urlopen, Request

ROOT = Path(__file__).resolve().parents[2]
FOCUS = json.loads((ROOT / "Config/Rennfokus.json").read_text(encoding="utf-8-sig"))
STORE = ROOT / "Saved/StelvioForestTest"
REPORT = ROOT / "Docs/VisualAudit/StelvioWald/check-report.json"


def clean(body):
    body = re.sub(r"<(script|style).*?</\1>", " ", body, flags=re.I | re.S)
    return " ".join(html.unescape(re.sub(r"<[^>]*>", " ", body)).split())


def fetch(url):
    with urlopen(Request(url, headers={"User-Agent": "Mozilla/5.0"}), timeout=25) as response:
        return response.read()


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--offline", action="store_true", help="Read archived calendar and PDF")
    parser.add_argument("--documents", type=Path, default=STORE/"DecOfficial")
    args = parser.parse_args()
    if (FOCUS["course"], FOCUS["mode"], FOCUS["fisSeason"], FOCUS["fisCodex"]) != ("Stelvio","Modern",2027,"0024"):
        raise ValueError("Wrong season or race")
    STORE.mkdir(exist_ok=True, parents=True)
    url = FOCUS["fisUrl"]
    local = STORE/"fis.html"
    raw = local.read_bytes() if args.offline else fetch(url)
    source = raw.decode("utf8")
    page = clean(source)
    if "Bormio" not in page or "0024 Downhill" not in page:
        raise ValueError("Unexpected FIS calendar response")
    if not args.offline:
        local.write_bytes(raw)
    dates = re.findall(r"(?:26|27|28) Dec (?:\d\d:\d\d )?002[234] Downhill(?: Training)?",page)
    files = sorted(set(re.findall(r"https://assets\.fis-ski\.com/DB/v2/download/competition-attachment/[a-f0-9-]+\.pdf",source)))
    docs = {p.name:p for p in args.documents.glob("*") if p.is_file() and p.suffix.lower() in {".pdf",".txt",".csv",".json"}}
    for url_pdf in files:
        dest = STORE/Path(url_pdf).name
        if not args.offline:
            data = fetch(url_pdf)
            if not data.startswith(b"%PDF"):
                raise ValueError("Unexpected attachment")
            dest.write_bytes(data)
        docs[url_pdf] = dest
    report = {"event":url, "calendar":dates,"offline":args.offline,"documents":[]}
    for key, file in docs.items():
        text = (subprocess.check_output(["pdftotext","-layout",str(file),"-"]).decode("utf8")
                if file.suffix.lower()==".pdf" else file.read_text(encoding="utf-8-sig"))
        hits = [n for n,line in enumerate(text.splitlines(),1)
                if re.search(r"\b(?:tor|gate|porta)\s*#?\s*28\b|\b(?:gps|utm|coordinates?|koordinaten|latitude|longitude)\b",line,re.I)]
        report["documents"].append({"source":key,"candidate_lines":hits,"has_text":bool(text.strip())})
    report["gate_28"] = "Keine automatische Übernahme. Fundstellen anhand der Originalunterlage prüfen."
    REPORT.parent.mkdir(parents=True,exist_ok=True)
    REPORT.write_text(json.dumps(report,ensure_ascii=False,indent=2)+"\n",encoding="utf8")
    print(dates, len(docs),"documents", [r["candidate_lines"] for r in report["documents"]])


if __name__ == "__main__":
    main()
