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
        EvidenceStore[(Game Evidence Store)]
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

    subgraph TrainingMeasurement[Training Results & Learning Evidence 1.0]
        Attempt[Immutable Training Attempt<br/>moves · timing · hints · source]
        Evaluator[Deterministic Evaluator<br/>legal replay · typed judgment]
        Result[Immutable Training Result<br/>trajectory · outcome · provenance]
        ResultStore[(Training Result Store)]
        TrainingEvidence[Immutable Training Learning Evidence]
        TrainingEvidenceStore[(Training Learning Evidence Store)]
        Player --> Attempt
        Session --> Attempt
        Session --> Evaluator
        Attempt --> Evaluator --> Result --> ResultStore
        Result --> TrainingEvidence --> TrainingEvidenceStore
    end

    TrainingPolicy[Training Evidence Policy<br/>capability · difficulty · assistance · correlation caps]
    TrainingEvidenceStore --> TrainingPolicy --> Model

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
    class Core,Engine,UCI,Process,Stockfish,Game,Analysis,Diagnosis,GameEvidence,EvidenceStore,Model,Curriculum,Activity,Decision,Catalog,Training,Session,Attempt,Evaluator,Result,ResultStore,TrainingEvidence,TrainingEvidenceStore,TrainingPolicy implemented;
    class Context,LLM future;
```

Solid arrows are implemented authority and data flows. Dashed arrows are future
boundaries. Training learning evidence remains distinct from game evidence and
enters Player Model only through its versioned interpretation policy. Stockfish supplies search
facts; it does not diagnose or coach. The LLM will receive structured conclusions
and explain them, never choose objectives or silently manufacture chess truth.
