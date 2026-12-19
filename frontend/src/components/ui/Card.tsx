import type { ReactNode } from "react";

interface CardProps {
  children: ReactNode;
  className?: string;
}

export function Card({ children, className = "" }: CardProps) {
  return (
    <div
      className={`rounded-lg border border-[var(--border-subtle)] bg-[var(--bg-surface)] p-5 ${className}`}
    >
      {children}
    </div>
  );
}
