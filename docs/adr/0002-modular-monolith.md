# ADR 0002: Modular Monolith with a Portable Core

- **Status:** Accepted
- **Decision date:** 2026-12-14

## Context

Suborno is one desktop input-method product. The core text engine is platform-independent; the TSF server and tray/settings host are Windows integration points. There is no independent deployment requirement for services or plugins.

## Decision

Keep a modular monolith with selective Clean/Hexagonal boundaries: `engine/` owns portable text processing; `layouts/` owns keyboard layout parsers; `platform/windows/tsf/` owns TSF/COM; `apps/desktop/` owns the native host; `infrastructure/` owns shared persistence, display, and legacy core code. Target-level CMake files express dependency direction. The engine may not include Windows, COM, TSF, app, or platform headers.

## Consequences

- No microservices, plugin ABI, or duplicate engine abstractions.
- A CTest architecture contract protects the engine include boundary.
- Legacy source trees remain separate until parity and runtime migration are verified.
