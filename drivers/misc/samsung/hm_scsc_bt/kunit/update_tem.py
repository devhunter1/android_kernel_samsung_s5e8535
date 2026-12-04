# Usage: python scripts/user_example/update_tem.py
import os
import json
import requests
from datetime import datetime

# ----------------------------------------------------------------------
# Configuration – adjust these values as needed for your environment
# ----------------------------------------------------------------------
PRODUCT_NAME = "BT D/D"
PROJECT_NAME = "telos"
# Execution time (optional, not used by the original Bash script)
EXEC_TIME = datetime.now().strftime("%Y-%m-%d %H:%M:%S")
# Commit key / CL – keep the same placeholder as in update_sam.py (not used by the Bash script)
SCM_KEY = "4fbaeb5dea082168674b1d5d935c575687e59e25"

# Path to the TEM report JSON file.
# The example data resides in `scripts/user_example/data/tem/report.json`.
REPORT_JSON_PATH = os.path.join(
    os.path.dirname(__file__),  # directory of this script
    "project_info.json",
)

# Path to the optional rawdata archive (empty placeholder file)
RAWDATA_PATH = os.path.join(
    os.path.dirname(__file__),
    "data.tar.gz",
)

# ----------------------------------------------------------------------
# Verify that the report file exists
# ----------------------------------------------------------------------
if not os.path.isfile(REPORT_JSON_PATH):
    raise FileNotFoundError(f"Report JSON not found at {REPORT_JSON_PATH}")

# ----------------------------------------------------------------------
# Prepare request headers and query parameters
# ----------------------------------------------------------------------
# The Bash script sends the product and project as query parameters.
# `requests` will handle URL‑encoding automatically, so no manual encoding is needed.
headers = {
    "Accept": "application/json",
    "X-requester": PRODUCT_NAME,
}

params = {
    "product": PRODUCT_NAME,
    "project": PROJECT_NAME,
}

# ----------------------------------------------------------------------
# Send the POST request with multipart/form-data (‑F "report=@$report_json")
# ----------------------------------------------------------------------
try:
    with open(REPORT_JSON_PATH, "rb") as report_file, open(RAWDATA_PATH, "rb") as rawdata_file:
        files = {"report": report_file, "rawdata": rawdata_file}
        response = requests.post(
            "http://macro.samsungds.net/api/pub/tem/update",
            headers=headers,
            params=params,
            files=files,
            verify=False,  # set to True with proper certificates in production
        )
    response.raise_for_status()
    print("TEM update succeeded:", response.status_code)
    try:
        resp_json = response.json()
        print("Response body (JSON):")
        print(json.dumps(resp_json, indent=2, ensure_ascii=False))
    except ValueError:
        print("Response body (raw):")
        print(response.text)
except requests.RequestException as exc:
    print("Failed to update TEM:", exc)