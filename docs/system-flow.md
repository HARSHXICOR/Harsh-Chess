# Chess Coach system flow and authority boundaries

```mermaid
flowchart TB
    Player([Player])

    subgraph ChessIntelligence[Chess Intelligence — facts only]
        Core[ChessCore<br/>rules · legal moves · FEN/SAN/PGN]
        Engine[ChessEngine contract]
        UCI[UCI client]
        Process[Process transport]
        Stockfish[Stockfish binary]
        Engine --> UCI --> Process --> Stockfish
    end

    subgraph Measurement[Measurement pipeline — no coaching decisions]
        Game[Game data]
        Analysis[Game Analysis<br/>scheduler · cache · pre/post evidence]
        Diagnosis[Chess Diagnosis<br/>engine facts · board facts · inferences]
        GameEvidence[Immutable Game PlayerEvidence]
        EvidenceStore[(Append-only Evidence Store)]
        Model[Player Model<br/>estimate · confidence · recency · trend]
        Game --> Analysis --> Diagnosis --> GameEvidence --> EvidenceStore --> Model
        Core --> Analysis
        Engine --> Analysis
    end

    subgraph DecisionAuthority[Decision authority — structured and deterministic]
        Curriculum[Available curriculum skills]
        Activity[Recent priority activity]
        Decision[Coaching Decision<br/>eligibility · prerequisites · ranking]
        Model --> Decision
        Curriculum --> Decision
        Activity --> Decision
    end

    subgraph TrainingSelection[Training Engine 1.0 — selection, not evaluation]
        Catalog[(Versioned Training Content Catalog)]
        Training[Training Engine<br/>fixed duration/allocation policy]
        Session[Training Session<br/>legal self-contained exercises]
        Decision --> Training
        Catalog --> Training --> Session --> Player
    end

    Player --> Game

    subgraph FutureFeedback[Future result/evidence boundary]
        Attempt[Training Attempt]
        Result[Training Result]
        TrainingEvidence[Immutable Training Evidence]
        Player -. response .-> Attempt
        Session -.-> Attempt -.-> Result -.-> TrainingEvidence -.-> EvidenceStore
    end

    subgraph Explanation[Future explanation authority]
        Context[Structured Coach Context<br/>facts · evidence · model · decision · result]
        LLM[LLM Coach<br/>explain · teach · question · encourage]
        Decision -.-> Context
        Diagnosis -.-> Context
        Result -.-> Context
        Context -.-> LLM -. language only .-> Player
    end

    classDef implemented fill:#dff7e5,stroke:#207a3c,color:#102a18;
    classDef future fill:#f4f4f5,stroke:#71717a,color:#27272a,stroke-dasharray: 5 5;
    class Core,Engine,UCI,Process,Stockfish,Game,Analysis,Diagnosis,GameEvidence,EvidenceStore,Model,Curriculum,Activity,Decision,Catalog,Training,Session implemented;
    class Attempt,Result,TrainingEvidence,Context,LLM future;
```

Solid arrows are implemented authority and data flows. Dashed arrows are future
boundaries. Stockfish supplies search facts; it does not diagnose or coach. The
LLM will receive structured conclusions and explain them, never choose objectives
or silently manufacture chess truth.
