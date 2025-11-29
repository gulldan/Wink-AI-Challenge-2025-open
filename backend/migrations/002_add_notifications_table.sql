-- Migration: Add notifications table
-- Created for storing user notifications in the database

CREATE TABLE IF NOT EXISTS notifications (
  id TEXT PRIMARY KEY,
  user_id TEXT, -- For future authentication support, currently NULL
  type TEXT NOT NULL, -- 'job_completed', 'job_failed', 'job_progress', 'system'
  title TEXT NOT NULL,
  message TEXT,
  read_at TIMESTAMPTZ,
  related_job_id TEXT REFERENCES jobs(id) ON DELETE SET NULL,
  related_task_id TEXT REFERENCES tasks(id) ON DELETE CASCADE,
  related_scene_id TEXT REFERENCES scenes(id) ON DELETE SET NULL,
  metadata JSONB, -- Additional data as JSON
  created_at TIMESTAMPTZ NOT NULL DEFAULT NOW()
);

-- Index for fast lookup of unread notifications by user
CREATE INDEX IF NOT EXISTS notifications_user_unread_idx 
  ON notifications(user_id, read_at) 
  WHERE read_at IS NULL;

-- Index for ordering by creation time (most recent first)
CREATE INDEX IF NOT EXISTS notifications_created_idx 
  ON notifications(created_at DESC);

-- Index for filtering by related entities
CREATE INDEX IF NOT EXISTS notifications_job_idx 
  ON notifications(related_job_id) 
  WHERE related_job_id IS NOT NULL;

CREATE INDEX IF NOT EXISTS notifications_task_idx 
  ON notifications(related_task_id) 
  WHERE related_task_id IS NOT NULL;

CREATE INDEX IF NOT EXISTS notifications_scene_idx 
  ON notifications(related_scene_id) 
  WHERE related_scene_id IS NOT NULL;

