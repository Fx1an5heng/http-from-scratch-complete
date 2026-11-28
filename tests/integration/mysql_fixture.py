"""Run CTest with a fresh MySQL 8 instance and an ephemeral account."""

import argparse
import contextlib
import os
import pathlib
import secrets
import shutil
import socket
import subprocess
import tempfile
import time


def choose_port():
    with socket.socket() as conn:
        conn.bind(("127.0.0.1", 0))
        return conn.getsockname()[1]


@contextlib.contextmanager
def mysql_environment():
    root = pathlib.Path(__file__).resolve().parents[2]
    for executable in ("mysql", "mysqld", "ctest"):
        if not shutil.which(executable):
            raise RuntimeError(f"{executable} is required")

    with tempfile.TemporaryDirectory(prefix="study-mysql-") as path:
        work = pathlib.Path(path)
        data = work / "data"
        socket_path = work / "mysql.sock"
        log_path = work / "mysqld.log"
        port = choose_port()
        server_cmd = ["mysqld", "--no-defaults", f"--datadir={data}", f"--log-error={log_path}"]
        subprocess.run([*server_cmd, "--initialize-insecure"], check=True, timeout=40)

        mysql_cmd = ["mysql", "--no-defaults", "--user=root", f"--socket={socket_path}"]
        with subprocess.Popen([*server_cmd, f"--port={port}", f"--socket={socket_path}",
                               f"--pid-file={work / 'mysqld.pid'}", "--skip-log-bin",
                               "--bind-address=127.0.0.1", "--skip-name-resolve", "--mysqlx=OFF", "--secure-file-priv=NULL",
                               "--innodb-buffer-pool-size=64M"]) as server:
            try:
                until = time.monotonic() + 15
                while subprocess.run([*mysql_cmd, "-e", "SELECT 1"], capture_output=True).returncode:
                    if time.monotonic() >= until or server.poll() is not None:
                        if log_path.exists():
                            print(log_path.read_text()[-6000:])
                        raise RuntimeError("Isolated MySQL could not start")
                    time.sleep(0.1)

                for file in sorted((root / "sql").glob("[0-9]*.sql")):
                    subprocess.run(mysql_cmd, input=file.read_bytes(), check=True, timeout=15)
                secret = secrets.token_hex(20)
                command = (
                    "CREATE USER 'study_test'@'127.0.0.1' IDENTIFIED BY '" + secret + "';"
                    "GRANT SELECT, INSERT, UPDATE, DELETE ON ai_study.* TO 'study_test'@'127.0.0.1';"
                )
                result = subprocess.run(mysql_cmd, input=command, text=True, capture_output=True, timeout=15)
                if result.returncode:
                    raise RuntimeError("Failed to provision disposable MySQL account")
                env = dict(os.environ, MYSQL_TEST_HOST=f"tcp://127.0.0.1:{port}",
                           MYSQL_TEST_USER="study_test", MYSQL_TEST_PASSWORD=secret)
                yield env
            finally:
                if server.poll() is None:
                    server.terminate()
                    try:
                        server.wait(12)
                    except subprocess.TimeoutExpired:
                        server.kill()


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("build", type=pathlib.Path)
    parser.add_argument("ctest_args", nargs=argparse.REMAINDER)
    options = parser.parse_args()
    with mysql_environment() as env:
        return subprocess.run(
            ["ctest", "--test-dir", str(options.build), "--output-on-failure", *options.ctest_args],
            env=env, timeout=180).returncode


if __name__ == "__main__":
    raise SystemExit(main())
