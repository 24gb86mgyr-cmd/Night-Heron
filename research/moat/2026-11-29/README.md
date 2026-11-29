# 10005 Research — The Moat Portfolio

Private research snapshot, 2026-11-29. Source: supplied six-page **The Moat Portfolio** PDF (original filename `Moat_Portfolio_Investment_Thesis(1).pdf`, SHA-256 `9478b68cf0ac9e68af6060e8ff2cb97384948384ac22f9f09b32b997d3387b86`, 124982 bytes). Original PDF is not included in this commit; archive it unchanged as `research/moat/2026-11-29/thesis.pdf` when available. The accompanying [JSON snapshot](snapshot.json) is a transcription of reported research, not a live data feed, account record, trade instruction or independently replicated backtest.

## Original strategy (pp. 1–2)
15 equal-weight companies (1/15 each; display 6.67%), quarterly rebalancing. Source PDF attributes the original GS scenario to a PortfoliosLab backtest captured 2026-11-11, pages 3–6 and 15. Reported 10-year annualized portfolio return 35.06%, S&P 500 total-return annualized 15.12%, historical maximum drawdown -36.23%; dividends included. These are source-reported historical results; original price histories, exact period, cost assumptions and replication inputs are unavailable here.

## Methodology (p. 3)
Five criteria rated 1–5: moat durability 30%, pricing power 20%, normalized returns on capital 20%, reinvestment runway 15%, financial resilience 15%. Weighted score = sum(weight × rating). Separate business quality from valuation, and distinguish entry barriers from control over realized economics. No underlying criterion-level ratings are present, so do not reverse-engineer or present fabricated component scores.

## Source scorecard (p. 4)
| Rank | Ticker | Group | Dominant moat | Reported score / 5 |
| --- | --- | --- | --- | ---: |
| 1 | MSFT | Durable | Enterprise switching costs | 4.93 |
| 2 | KO | Durable | Brand and distribution | 4.63 |
| 3 | AAPL | Durable | Integrated ecosystem | 4.60 |
| 4 | GOOGL | Durable | Search and advertising scale | 4.58 |
| 5 | BRK.B | Durable | Float and capital allocation | 4.50 |
| 6 | NVDA | Specialized | CUDA and platform effects | 4.43 |
| 7 | HWM | Specialized | Aerospace qualifications | 4.33 |
| 8 | AMZN | Specialized | Logistics and cloud scale | 4.30 |
| 9 | ATEYY | Specialized | Chip-test qualifications | 4.25 |
| 10 | LLY | Specialized | Drug innovation and IP | 4.18 |
| 11 | MATX | Cyclical | Jones Act and route network | 3.65 |
| 12 | GS | Cyclical | Institutional relationships | 3.58 |
| 13 | MPC | Cyclical | Integrated refining footprint | 3.48 |
| 14 | VLO | Cyclical | Complex refinery economics | 3.33 |
| 15 | MU | Cyclical | Advanced memory manufacturing | 3.30 |

## Research advantages and concentration (p. 5)
ATEYY: customer qualification and precision engineering. MATX: Jones Act restrictions and established routes. HWM: metallurgy and production qualifications. VLO: feedstock flexibility and scarce capacity. MPC: geographic reach and integrated logistics. Source reports MU and ATEYY together contributed 55.2% of volatility in the original trailing-year analysis (PortfoliosLab p. 16). This is period-specific, not a forecast. Refiners share crack-spread exposure; semiconductor names share industry investment-cycle risk.

## Proposed revision (p. 6)
GS (3.58) to JPM (4.33): deposits, corporate payments and diversified banking. Fourteen other holdings unchanged; 15 equal-weight positions. This is a proposal, not a completed trade or part of the original backtest. No proposed-scenario performance metrics are available.

## Proposed product requirements (not implemented)
- Research registry: immutable dated source snapshots and separate versioned methodology, with explicit evidence, rating rationale, analyst, as-of date and review status per criterion.
- Moat scorecard: preserve historical reported scores; compute new scores only with all five valid ratings, normalized weights, explicit precision and version. Missing ratings must stay missing.
- Separate valuation analysis, market-data provenance and risk/concentration from qualitative franchise scores.
- Scenario comparison: exact 1/N weights, separate GS/JPM scenarios; matched data dates, benchmark, rebalance policy, dividends, costs and corporate actions. Flag survivorship, selection and look-ahead bias.
- Risk view: sector/cycle exposures, correlation, drawdown and volatility contributions, with defined windows and calculation methods.
- Web and embedded clients consume compact, read-only research summaries; calculations and storage belong in the future data/API layer. No automated trade execution.
- Tests: validate schema and weights, unique tickers, missing factor data, scenario separation and historical metric labeling.

The source is qualitative research, not a promise of future returns. No live data, credentials, account connection, trading, firmware or web behavior is introduced by this snapshot.
