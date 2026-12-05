# Reproducible Fenestra dependency. Update both values together after running
# tools/verify/fenestra_archive_hash.py and reviewing framework changes.
set(DEVCARD_FENESTRA_VERSION "0.2.1-beta.143+3458fef")
set(DEVCARD_FENESTRA_COMMIT "3458fef1e56d52f70c0d43211f8431985817d517")
set(DEVCARD_FENESTRA_ARCHIVE_URL
    "https://github.com/LinYuwei82/fenestra/archive/${DEVCARD_FENESTRA_COMMIT}.tar.gz")
set(DEVCARD_FENESTRA_ARCHIVE_SHA256
    "8896dce5e818bf6cbbf37dc86720f0465ce5558f1ac9774582c283aaa6f0115f"
    CACHE STRING "Fenestra source archive SHA256")
set(DEVCARD_FENESTRA_SOURCE_DIR "" CACHE PATH "Local Fenestra checkout (development only)")
