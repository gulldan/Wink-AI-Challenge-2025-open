import { Toaster } from "@/components/ui/toaster"
import { TooltipProvider } from "@/components/ui/tooltip"
import { QueryClient, QueryClientProvider } from "@tanstack/react-query"
import { BrowserRouter, Routes, Route } from "react-router-dom"
import { LanguageProvider } from "@/contexts/LanguageContext"
import { ApiProvider } from "@/contexts/ApiProvider"
import Index from "./pages/Index"
import Project from "./pages/Project"
import Scene from "./pages/Scene"
import Editor from "./pages/Editor"
import Animator from "./pages/Animator"
import ScenePreview from "./pages/ScenePreview"
import Storyboard from "./pages/Storyboard"
import NotFound from "./pages/NotFound"
import { NotificationProvider } from "@/contexts/NotificationCenter"

const queryClient = new QueryClient()

const App = () => (
  <QueryClientProvider client={queryClient}>
    <ApiProvider>
      <LanguageProvider>
        <NotificationProvider>
          <TooltipProvider>
            <Toaster />
            <BrowserRouter>
              <Routes>
                <Route path="/" element={<Index />} />
                <Route path="/project/:id" element={<Project />} />
                <Route path="/scene/:id" element={<Scene />} />
                <Route path="/editor/:id" element={<Editor />} />
                <Route path="/animator/:id" element={<Animator />} />
                <Route path="/scene-preview/:id" element={<ScenePreview />} />
                <Route path="/storyboard/:id" element={<Storyboard />} />
                {/* ADD ALL CUSTOM ROUTES ABOVE THE CATCH-ALL "*" ROUTE */}
                <Route path="*" element={<NotFound />} />
              </Routes>
            </BrowserRouter>
          </TooltipProvider>
        </NotificationProvider>
      </LanguageProvider>
    </ApiProvider>
  </QueryClientProvider>
)

export default App
