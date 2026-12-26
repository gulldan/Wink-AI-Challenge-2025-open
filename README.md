**English** · [Русский](README.ru.md)

# Wink AI Challenge 2025 · From screenplay to storyboard

Our team, Kvadriceps, built a prototype for planning shots before filming. Upload a screenplay as a PDF or DOCX, choose a scene and break it into shots. The team can then review individual frames, compare versions and leave comments before exporting the storyboard.

[User walkthrough](docs/user-flow.md) · [System architecture](docs/system-architecture.md) · [Deployment notes](docs/deploy.md) · [Wink AI Challenge](https://challenge.wink.ru/)

## One scene in three shots

> The last train pulls away. A red umbrella is still on the bench. A station attendant picks it up.

Here is a hand-written example of the decisions a crew can review together.

| Shot | Framing | What to check |
| --- | --- | --- |
| 1 | Wide shot of the empty platform as the train leaves | Can we see the bench before the cut? |
| 2 | Close-up of the red umbrella on the bench | Is the handle still pointing toward the tracks? |
| 3 | Medium shot of the attendant lifting the umbrella | Does the attendant reach for the correct end of the umbrella? |

For a note about the handle, open the second shot in the [scene preview](frontend/src/pages/ScenePreview.tsx), request a new version and compare it with the [earlier frames](frontend/src/features/scene-preview/components/GenerationGallery.tsx). The [export controls](frontend/src/features/scene-preview/hooks/useExportJobs.ts) let the team prepare the result for review.

## How a scene becomes a frame

- **Scene breakdown.** The React client uploads the document to the C++ backend over gRPC-Web. Apache Tika extracts the text. Background workers split it into scenes and identify the characters.
- **Shot planning.** The language model follows a [prompt template](resources/storyboard/prompt_template.md) and returns a [structured plan](resources/storyboard/structured_output_schema.json). Each shot has an ID, a sequence of image operations and a reference to its final frame.
- **Images and review.** The [Qwen Image service](image_gen/README.md) generates and edits frames. PostgreSQL tracks project data, MinIO stores files and Valkey manages job queues. The interface supports comments and PDF, ZIP or PNG export.

## Before starting the services

The [Compose file](devops/docker-compose.yml) is the best place to check which services actually start. With Docker Compose installed, run these commands from the repository root to list the base services and compare them with the language model profile. Neither command starts containers.

```bash
cd devops
docker compose --env-file ./dev.env config --services
docker compose --env-file ./dev.env --profile llm config --services
```

The `llm` profile adds SGLang. The `ml-service` block is commented out. To render images, run the image service separately and point `ML_SERVICE_BASE_URL` at it. The [deployment guide](docs/deploy.md) recommends 80 GB of GPU memory when both models share a host. Some of its examples assume that both services are enabled.

**Use a disposable test script on an isolated host.** The sample configuration publishes service ports and requests anonymous access to the MinIO bucket. Replace the sample credentials, restrict network access and make the bucket private before uploading confidential material.

[Infrastructure notes](devops/README.md) · [Backend](backend/) · [Frontend](frontend/) · [License](LICENSE)
