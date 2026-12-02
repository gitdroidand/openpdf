# Architecture Documentation

This directory describes the architecture that exists in the repository today, the contracts that keep its modules independent, and the rules that future changes should preserve.

> **Status convention:** "Implemented" describes behavior represented in the current source tree. "Planned" describes a direction or contract that is not yet a complete product feature. Do not use this documentation as evidence that an unimplemented feature is available to users.

## Reading order

1. [System overview](overview.md) — architectural style, runtime composition, and major flows.
2. [Module boundaries](module-boundaries.md) — responsibilities, dependency rules, and source layout.
3. [PDF engine integration](pdf-engine.md) — engine interfaces, PDFium adapter, and capability boundary.
4. [Rendering pipeline](rendering.md) — layout, scheduling, cancellation, and memory cache.
5. [Library and persistence](persistence-and-library.md) — SQLite model, indexing, scanning, and thumbnail storage.
6. [Platform integration](platform-integration.md) — native dialogs, filesystem watching, shell integration, and single-instance routing.
7. [Testing strategy](testing.md) — test targets, responsibilities, and validation expectations.

Dependency and third-party notice information is maintained separately in [the licensing document](../licensing/dependencies.md).

## Scope

The current application is a C++23 / Qt 6 desktop modular monolith. Its implemented product center is PDF reading and the supporting document library. Editing, conversion, and advanced security are product directions; they must not be described as complete modules until their code, contracts, and tests exist.

## Keeping these documents accurate

When a change modifies a public interface, module dependency, persistent schema, runtime ownership, threading behavior, or external dependency:

- Update the corresponding architecture page in the same change.
- Include migration and compatibility notes for persistent-data changes.
- Document limitations and unverified behavior explicitly.
- Keep examples aligned with the actual public headers.
