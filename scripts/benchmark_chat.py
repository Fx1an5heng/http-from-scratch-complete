"""Benchmark chat with isolated MySQL, actual Redis and a local model fixture."""

import argparse
import contextlib
import os
import pathlib
import shutil
import subprocess
import sys
import tempfile
import time
from concurrent.futures import ThreadPoolExecutor
from math import ceil
from unittest.mock import patch

ROOT = pathlib.Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tests" / "integration"))

from mysql_fixture import mysql_environment
from test_features import listening, mock_provider, register, until
from test_study_app import free_port, login, run_server


@contextlib.contextmanager
def redis_fixture(port):
    with tempfile.TemporaryDirectory(prefix="study-benchmark-redis-") as work, subprocess.Popen(
        ["redis-server", "--bind", "127.0.0.1", "--port", str(port), "--save", "",
         "--appendonly", "no", "--dir", work], stdout=subprocess.DEVNULL
    ) as redis:
        try:
            until(lambda: listening(port))
            yield
        finally:
            redis.terminate()
            redis.wait(6)


def round_trips(user, path, turns):
    writes, reads = [], []
    for index in range(turns):
        start = time.perf_counter_ns()
        body = {"question": f"问答 {index}"} if index else {}
        result = user.request("POST", path + "/reply", body)
        writes.append((time.perf_counter_ns() - start) / 1e6)
        assert result["answer"] == "Answer from benchmark"
        start = time.perf_counter_ns()
        conversation = user.request("GET", path)
        reads.append((time.perf_counter_ns() - start) / 1e6)
        assert len(conversation["messages"]) == 2 * (index + 1)
        assert conversation["messages"][-1]["content"] == result["answer"]
    return writes, reads


def describe(name, samples):
    ordered = sorted(samples)
    fields = [f"p{p}={ordered[ceil(len(ordered) * p / 100) - 1]:.2f}ms" for p in (50, 95, 99)]
    print(name, f"n={len(samples)}", *fields, f"max={ordered[-1]:.2f}ms")


def redis_connections(port):
    output = subprocess.check_output(["redis-cli", "--raw", "-p", str(port), "INFO", "stats"],
                                     text=True, timeout=3)
    return int(next(line.partition(":")[2] for line in output.splitlines()
                    if line.startswith("total_connections_received:")))


def run(executable, clients, turns):
    port, store = free_port(), free_port()
    with mysql_environment() as database, patch.dict("os.environ", database), redis_fixture(store), \
            mock_provider() as (model, _):
        env = {"REDIS_HOST": "127.0.0.1", "REDIS_PORT": str(store), "REDIS_POOL_SIZE": "8",
               "REDIS_AUTH_LIMIT": str(clients * 2), "REDIS_API_LIMIT": "10000",
               "HTTP_IO_THREADS": "2", "HTTP_WORKERS": "8", "MYSQL_POOL_SIZE": "8",
               "AI_URL": model + "/bailian", "AI_MODEL": "benchmark", "AI_DEEPSEEK_API_KEY": "",
               "AI_DEEPSEEK_API_KEY_FILE": "", "AI_RAG_URL": "", "AI_TOOLS_URL": ""}
        with run_server(executable, port, env):
            accounts = [login(port, register(port)) for _ in range(clients)]
            paths = []
            for user in accounts:
                created = user.request("POST", "/api/conversations",
                    {"title": "Benchmark", "question": "第一条", "model": "bailian"}, expected=201)
                paths.append("/api/conversations/" + created["conversation_id"])
            before = redis_connections(store)
            start = time.perf_counter()
            with ThreadPoolExecutor(max_workers=clients) as pool:
                samples = list(pool.map(lambda pair: round_trips(*pair, turns), zip(accounts, paths)))
            elapsed = time.perf_counter() - start
            after = redis_connections(store)
            print(f"{clients=} {turns=} requests={clients * turns * 2} failures=0 "
                  f"elapsed={elapsed:.3f}s rate={clients * turns * 2 / elapsed:.1f}/s")
            describe("POST reply", [value for writes, _ in samples for value in writes])
            describe("GET history", [value for _, reads in samples for value in reads])
            print(f"Redis TCP connections opened during measurement: {after - before - 1}")
            assert 0 <= after - before - 1 <= 8

        # Under the same real Redis, also verify that the rejected path returns 429.
        env.update(REDIS_PREFIX="benchmark-throttle", REDIS_API_LIMIT="1")
        with run_server(executable, port, env):
            user = login(port, register(port))
            user.request("GET", "/api/me")
            headers = {}
            user.request("GET", "/api/me", expected=429, response_headers=headers)
            assert int(headers["retry-after"]) > 0
            print("Redis route limit: request 2 returned 429 with Retry-After")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("executable", type=pathlib.Path)
    parser.add_argument("--clients", type=int, choices=range(1, 17), default=8)
    parser.add_argument("--turns", type=int, choices=range(1, 41), default=25)
    args = parser.parse_args()
    for name in ("redis-server", "redis-cli"):
        if not shutil.which(name):
            parser.error(f"{name} is required")
    run(str(args.executable.resolve(strict=True)), args.clients, args.turns)
