#!/usr/bin/env python3
"""Isolated real-server review catalog; transient credentials stay in memory.

BOOKSYNC_E2E_KIT and BOOKSYNC_E2E_STATE identify an already owned local Docker
server. Upload only the clean seed EPUBs into our new private library, scope a
new user to it, run the requested profiles, then remove only our test resources.
"""

from pathlib import Path
import os, sys, json, uuid, secrets, subprocess, time, hashlib, urllib.parse
import tempfile, zipfile, shutil, re

kitroot = Path(os.environ["BOOKSYNC_E2E_KIT"])
sys.path.insert(0, str(kitroot))
import kit

state = Path(os.environ["BOOKSYNC_E2E_STATE"])
ports = json.loads((state / "ports.json").read_text())
base = "http://127.0.0.1:" + str(ports["app"])
catalog = Path(os.environ.get("BOOKSYNC_REVIEW_CATALOG", str(state)))
manifest = json.loads((catalog / "manifest.json").read_text())
# All owned review seed covers are real artwork. Do not mutate Orbify's shared
# seed library or persist its manifest credentials into a temporary catalog.
review_catalog = None
if "BOOKSYNC_REVIEW_CATALOG" not in os.environ:
    review_catalog = tempfile.TemporaryDirectory(prefix="booksync-review-art-")
    output = Path(review_catalog.name)
    (output / "library").mkdir()
    art = Path(__file__).parent / "fixtures/library-covers"
    source_catalog = catalog
    manifest = {
        "books": [
            {k: book[k] for k in ("file", "title", "cover")}
            for book in manifest["books"]
        ]
    }
    for i, book in enumerate(manifest["books"]):
        source = source_catalog / "library" / book["file"]
        target = output / "library" / book["file"]
        if not book["cover"]:
            shutil.copyfile(source, target)
            continue
        image = art / ["earth.jpg", "horizons.png", "quiet.png"][i % 3]
        photo = image.suffix == ".jpg"
        book["title"] = ["Earth Portrait", "Wild Horizons", "The Quiet Hour"][
            i % 3
        ] + f" {i + 1:02}"
        with zipfile.ZipFile(source) as old, zipfile.ZipFile(target, "w") as new:
            for entry in old.infolist():
                data = old.read(entry.filename)
                if entry.filename == "OEBPS/cover.png":
                    if photo:
                        entry.filename = "OEBPS/cover.jpg"
                    data = image.read_bytes()
                elif entry.filename == "OEBPS/content.opf":
                    data = re.sub(
                        rb"<dc:title>.*?</dc:title>",
                        b"<dc:title>" + book["title"].encode() + b"</dc:title>",
                        data,
                        count=1,
                    )
                    before = b'href="cover.png" media-type="image/png"'
                    if photo:
                        assert before in data
                        data = data.replace(
                            before, b'href="cover.jpg" media-type="image/jpeg"'
                        )
                new.writestr(entry, data)
    (output / "manifest.json").write_text(json.dumps(manifest))
    catalog = output
admin = kit.Admin(base=base, token=(state / "admin-token").read_text().strip())
# A retained token can expire between review rounds. Renew only in memory;
# Admin.sign_in() would persist it, which this review helper must never do.
status, _ = kit.request(
    "GET", base + "/api/v1/libraries", {"Authorization": "Bearer " + admin.token}
)
if status == 401:
    status, body = kit.request(
        "POST",
        base + "/api/v1/auth/login",
        payload={"username": kit.ENV["E2E_USER"], "password": kit.ENV["E2E_PASSWORD"]},
    )
    if status != 200:
        raise RuntimeError("Owned review server admin login failed")
    admin.token = json.loads(body)["accessToken"]
else:
    assert status == 200
run_id = uuid.uuid4().hex[:10]
folder = "/data/review-library-" + run_id
containers = subprocess.check_output(
    ["docker", "ps", "--filter", "publish=" + str(ports["app"]), "--format", "{{.ID}}"],
    text=True,
).splitlines()
assert len(containers) == 1, "Expected the owned local server container"
container = containers[0]
subprocess.run(["docker", "exec", container, "mkdir", "-p", folder], check=True)
owner = subprocess.check_output(
    ["docker", "exec", container, "stat", "-c", "%u:%g", "/data/library"], text=True
).strip()
assert all(part.isdigit() for part in owner.split(":"))
subprocess.run(["docker", "exec", container, "chown", owner, folder], check=True)
subprocess.run(["docker", "exec", container, "chmod", "0770", folder], check=True)
lib = admin.call(
    "POST",
    "/libraries",
    {
        "name": "Library visual review " + run_id,
        "icon": "book",
        "folders": [folder],
        "watch": False,
    },
)
libid = lib["id"]
print("Isolated review library created", flush=True)
user = None
try:
    for book in manifest["books"]:
        admin.upload(libid, catalog / "library" / book["file"])
    print("Clean EPUB uploads completed", flush=True)
    deadline = time.monotonic() + 240
    while time.monotonic() < deadline:
        rows = admin.call(
            "POST",
            "/libraries/" + str(libid) + "/books",
            {"pagination": {"page": 0, "size": 200}},
        ).get("items", [])
        if len(rows) == len(manifest["books"]) and all(
            b.get("title") in {x["title"] for x in manifest["books"]} for b in rows
        ):
            break
        time.sleep(2)
    else:
        raise RuntimeError("Clean catalog ingestion did not finish")
    password = "ReviewA1" + secrets.token_hex(24)
    name = "review-" + run_id
    user = admin.call(
        "POST",
        "/users",
        {
            "username": name,
            "name": "Library visual review",
            "email": name + "@example.invalid",
            "permissionNames": ["koreader_sync", "library_download"],
            "libraryIds": [libid],
        },
    )
    token = urllib.parse.parse_qs(urllib.parse.urlsplit(user["resetUrl"]).query)[
        "token"
    ][0]
    status, _ = kit.request(
        "POST",
        base + "/api/v1/auth/reset-password",
        {"Content-Type": "application/json"},
        {"token": token, "newPassword": password},
    )
    assert status == 204
    status, body = kit.request(
        "POST",
        base + "/api/v1/auth/login",
        {"Content-Type": "application/json"},
        {"username": name, "password": password},
    )
    assert status == 200
    auth = json.loads(body)["accessToken"]
    syncuser = "catalog-" + run_id
    syncpass = "ReviewA1" + secrets.token_hex(24)
    status, _ = kit.request(
        "POST",
        base + "/api/v1/koreader/credentials",
        {"Authorization": "Bearer " + auth, "Content-Type": "application/json"},
        {"username": syncuser, "password": syncpass},
    )
    assert status in (200, 201)
    env = dict(
        os.environ,
        BOOKSYNC_E2E_STATE=str(state),
        BOOKSYNC_REVIEW_CATALOG=str(catalog),
        BOOKSYNC_REVIEW_USER=syncuser,
        BOOKSYNC_REVIEW_KEY=hashlib.md5(syncpass.encode()).hexdigest(),
        BOOKSYNC_REVIEW_CLEAN="1",
    )
    for checkout, profile in [(sys.argv[1], x) for x in sys.argv[2:]]:
        subprocess.run(
            [sys.executable, "test/simulator/live_catalog.py", profile],
            cwd=checkout,
            env=env,
            check=True,
        )
    print(
        "Isolated real-provider visual review passed; no credentials persisted",
        flush=True,
    )
finally:
    if user:
        admin.call("DELETE", "/users/" + str(user["id"]), ok=(200, 204))
    admin.call("DELETE", "/libraries/" + str(libid), ok=(200, 204))
    # Only our newly created, uniquely named test folder is removed.
    subprocess.run(
        ["docker", "exec", container, "rmdir", folder],
        check=False,
        stdout=subprocess.DEVNULL,
        stderr=subprocess.DEVNULL,
    )

if review_catalog:
    review_catalog.cleanup()
