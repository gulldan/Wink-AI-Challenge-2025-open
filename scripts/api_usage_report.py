#!/usr/bin/env python3
"""Analyze gRPC API usage in the frontend."""
from __future__ import annotations

import argparse
import re
from dataclasses import dataclass
from pathlib import Path
from typing import Dict, Iterable, List, Mapping

DEFAULT_PROTO_FILES = [
    Path("backend/grpc/wink/v1/task.proto"),
    Path("backend/grpc/wink/v1/upload.proto"),
]
DEFAULT_FRONTEND_DIR = Path("frontend/src")
SERVICE_ALIASES = {
    "TaskService": "task",
    "UploadService": "upload",
}


@dataclass
class RpcUsage:
    service: str
    rpc: str
    camel_name: str
    count: int

    @property
    def used(self) -> bool:
        return self.count > 0


ServiceMap = Mapping[str, List[str]]


def parse_proto_services(files: Iterable[Path]) -> ServiceMap:
    services: Dict[str, List[str]] = {}
    service_pattern = re.compile(r"^\s*service\s+(?P<name>\w+)\s*\{")
    rpc_pattern = re.compile(r"^\s*rpc\s+(?P<name>\w+)\s*\(")

    for proto_path in files:
        if not proto_path.exists():
            raise FileNotFoundError(f"Proto file not found: {proto_path}")

        current_service: str | None = None
        with proto_path.open("r", encoding="utf-8") as handle:
            for raw_line in handle:
                line = raw_line.strip()
                if not line or line.startswith("//"):
                    continue

                if current_service is None:
                    match = service_pattern.match(raw_line)
                    if match:
                        current_service = match.group("name")
                        services.setdefault(current_service, [])
                    continue

                if line.startswith("}"):
                    current_service = None
                    continue

                rpc_match = rpc_pattern.match(raw_line)
                if rpc_match and current_service:
                    services[current_service].append(rpc_match.group("name"))

    return services


def to_camel_case(name: str) -> str:
    if not name:
        return name
    return name[0].lower() + name[1:]


def count_usage(frontend_dir: Path, alias: str, method: str) -> int:
    pattern = re.compile(rf"\b\w+(?:Clients|clients)?\??\.{alias}\??\.{method}\b")
    count = 0
    for path in frontend_dir.rglob("*.ts*"):
        if path.is_dir():
            continue
        try:
            text = path.read_text(encoding="utf-8")
        except UnicodeDecodeError:
            continue
        count += len(pattern.findall(text))
    return count


def analyze_usage(proto_services: ServiceMap, frontend_dir: Path) -> List[RpcUsage]:
    usages: List[RpcUsage] = []
    for service, rpc_names in proto_services.items():
        alias = SERVICE_ALIASES.get(service)
        if not alias:
            continue
        for rpc in rpc_names:
            camel = to_camel_case(rpc)
            count = count_usage(frontend_dir, alias, camel)
            usages.append(RpcUsage(service=service, rpc=rpc, camel_name=camel, count=count))
    return usages


def build_markdown(usages: List[RpcUsage]) -> str:
    by_service: Dict[str, List[RpcUsage]] = {}
    for usage in usages:
        by_service.setdefault(usage.service, []).append(usage)

    lines: List[str] = []
    lines.append("# Frontend gRPC API Usage Report\n")
    lines.append("| Service | Used RPCs | Total RPCs | Coverage |\n")
    lines.append("| --- | --- | --- | --- |\n")

    for service, entries in sorted(by_service.items()):
        total = len(entries)
        used = sum(1 for entry in entries if entry.used)
        coverage = 0.0 if total == 0 else used / total * 100
        lines.append(f"| {service} | {used} | {total} | {coverage:.1f}% |\n")

    lines.append("\n## Unused RPCs\n")
    for service, entries in sorted(by_service.items()):
        unused = [entry.rpc for entry in entries if not entry.used]
        if not unused:
            continue
        lines.append(f"\n### {service}\n")
        for rpc in unused:
            lines.append(f"- {rpc}\n")

    return "".join(lines)


def main() -> None:
    parser = argparse.ArgumentParser(description="Analyze frontend usage of gRPC APIs")
    parser.add_argument(
        "--frontend-dir",
        type=Path,
        default=DEFAULT_FRONTEND_DIR,
        help="Path to the frontend source directory",
    )
    parser.add_argument(
        "--proto",
        type=Path,
        nargs="*",
        default=DEFAULT_PROTO_FILES,
        help="Proto files to analyze",
    )
    parser.add_argument(
        "--output",
        type=Path,
        help="Optional path to write the Markdown report",
    )
    args = parser.parse_args()

    services = parse_proto_services(args.proto)
    usages = analyze_usage(services, args.frontend_dir)
    markdown = build_markdown(usages)

    if args.output:
        args.output.parent.mkdir(parents=True, exist_ok=True)
        args.output.write_text(markdown, encoding="utf-8")

    print(markdown)


if __name__ == "__main__":
    main()
