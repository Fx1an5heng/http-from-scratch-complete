"""使用临时独立 MySQL 8 实例和随机测试账号运行 CTest。"""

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

    # 1. 创建临时工作目录并分配空闲端口
    with tempfile.TemporaryDirectory(prefix="study-mysql-") as path:
        work = pathlib.Path(path)
        data = work / "data"
        socket_path = work / "mysql.sock"
        log_path = work / "mysqld.log"
        port = choose_port()
        # 2. 初始化全新的空 MySQL 数据目录
        server_cmd = ["mysqld", "--no-defaults", f"--datadir={data}", f"--log-error={log_path}"]
        subprocess.run([*server_cmd, "--initialize-insecure"], check=True, timeout=40)

        # 3. 启动临时 mysqld 进程（仅监听 127.0.0.1，关闭 binlog）
        mysql_cmd = ["mysql", "--no-defaults", "--user=root", f"--socket={socket_path}"]
        with subprocess.Popen([*server_cmd, f"--port={port}", f"--socket={socket_path}",
                               f"--pid-file={work / 'mysqld.pid'}", "--skip-log-bin",
                               "--bind-address=127.0.0.1", "--skip-name-resolve", "--mysqlx=OFF", "--secure-file-priv=NULL",
                               "--innodb-buffer-pool-size=64M"]) as server:
            try:
                # 4. 轮询等待 SELECT 1 成功，确认数据库可连接
                until = time.monotonic() + 15
                while subprocess.run([*mysql_cmd, "-e", "SELECT 1"], capture_output=True).returncode:
                    if time.monotonic() >= until or server.poll() is not None:
                        if log_path.exists():
                            print(log_path.read_text()[-6000:])
                        raise RuntimeError("Isolated MySQL could not start")
                    time.sleep(0.1)

                # 5. 按序号依次执行 sql/ 目录下的建表迁移脚本
                for file in sorted((root / "sql").glob("[0-9]*.sql")):
                    subprocess.run(mysql_cmd, input=file.read_bytes(), check=True, timeout=15)
                # 6. 创建随机密码的最小权限测试账号
                secret = secrets.token_hex(20)
                command = (
                    "CREATE USER 'study_test'@'127.0.0.1' IDENTIFIED BY '" + secret + "';"
                    "GRANT SELECT, INSERT, UPDATE, DELETE ON ai_study.* TO 'study_test'@'127.0.0.1';"
                )
                result = subprocess.run(mysql_cmd, input=command, text=True, capture_output=True, timeout=15)
                if result.returncode:
                    raise RuntimeError("Failed to provision disposable MySQL account")
                # 7. 把临时数据库地址和凭据注入环境变量，交给 CTest 使用
                env = dict(os.environ, MYSQL_TEST_HOST=f"tcp://127.0.0.1:{port}",
                           MYSQL_TEST_USER="study_test", MYSQL_TEST_PASSWORD=secret)
                yield env #交还给demo
            finally:
                # 8. 测试结束：关闭临时 mysqld 进程（退出 with 后自动清理临时目录）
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
