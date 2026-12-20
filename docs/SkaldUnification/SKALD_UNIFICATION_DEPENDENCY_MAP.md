# Proposed migration dependencies

```mermaid
flowchart TD
 A[U00 governing source review] --> B[U01 versioned canonical data]
 B --> C[U02 campaign]
 B --> D[U03 movement and geometry]
 D --> E[U04 combat resolution]
 B --> E
 E --> F[U05 factions and abilities]
 C --> G[U06 reconciliation and persistence]
 F --> G
 G --> H[U07 siege]
 G --> I[U08 persistent campaign effects]
 H --> J[U09 AI and presentation]
 I --> J
 J --> K[U10 parity certification]
```

Plan persistent identity and schema contracts early in U01. The U06 migration depends on both campaign commitments and tactical outcomes. U04 resolution contexts should anticipate the distinct siege and artifact interactions before their implementation. Automated test traceability starts in U01 and continues throughout.
