import { apiFetch } from "./client";
import type {
  ApiMessageResponse,
  CampusEdgeDto,
  CampusNodeDto,
  ShortestPathResultDto,
} from "../types/api";

// Matches backend/models/CampusNode.h validTypes() exactly
export const CAMPUS_NODE_TYPES = [
  "Hostel",
  "Maintenance",
  "Academic",
  "Library",
  "Mess",
  "Sports",
  "Medical",
  "Admin",
  "Gate",
  "Junction",
] as const;

export type CampusNodeType = (typeof CAMPUS_NODE_TYPES)[number];

export async function getCampusGraph(): Promise<{
  nodes: CampusNodeDto[];
  edges: CampusEdgeDto[];
}> {
  const res = await apiFetch<{
    ok: boolean;
    nodes: CampusNodeDto[];
    edges: CampusEdgeDto[];
  }>("/api/campus");
  return { nodes: res.nodes, edges: res.edges };
}

export async function addCampusNode(payload: {
  name: string;
  type: CampusNodeType;
}): Promise<ApiMessageResponse & { nodeId: string }> {
  return apiFetch<ApiMessageResponse & { nodeId: string }>("/api/campus/nodes", {
    method: "POST",
    body: payload,
  });
}

export async function updateCampusNode(
  nodeId: string,
  payload: { name: string; type: CampusNodeType }
): Promise<ApiMessageResponse> {
  return apiFetch<ApiMessageResponse>(
    `/api/campus/nodes/${encodeURIComponent(nodeId)}`,
    {
      method: "PATCH",
      body: payload,
    }
  );
}

export async function removeCampusNode(nodeId: string): Promise<ApiMessageResponse> {
  return apiFetch<ApiMessageResponse>(
    `/api/campus/nodes/${encodeURIComponent(nodeId)}`,
    {
      method: "DELETE",
    }
  );
}

export async function addCampusEdge(payload: {
  fromNodeId: string;
  toNodeId: string;
  distanceMetres: number;
}): Promise<ApiMessageResponse> {
  return apiFetch<ApiMessageResponse>("/api/campus/edges", {
    method: "POST",
    body: payload,
  });
}

export async function updateCampusEdge(payload: {
  fromNodeId: string;
  toNodeId: string;
  distanceMetres: number;
}): Promise<ApiMessageResponse> {
  return apiFetch<ApiMessageResponse>("/api/campus/edges", {
    method: "PATCH",
    body: payload,
  });
}

export async function removeCampusEdge(
  fromNodeId: string,
  toNodeId: string
): Promise<ApiMessageResponse> {
  const params = new URLSearchParams({ from: fromNodeId, to: toNodeId });
  return apiFetch<ApiMessageResponse>(`/api/campus/edges?${params.toString()}`, {
    method: "DELETE",
  });
}

export async function findShortestRoute(
  fromNodeId: string,
  toNodeId: string
): Promise<ShortestPathResultDto> {
  const params = new URLSearchParams({ from: fromNodeId, to: toNodeId });
  const res = await apiFetch<{ ok: boolean; route: ShortestPathResultDto }>(
    `/api/routes?${params.toString()}`
  );
  return res.route;
}

export async function findRouteToComplaintBlock(
  complaintId: string,
  fromNodeId: string
): Promise<ShortestPathResultDto> {
  const params = new URLSearchParams({ from: fromNodeId });
  const res = await apiFetch<{ ok: boolean; route: ShortestPathResultDto }>(
    `/api/routes/complaint/${encodeURIComponent(complaintId)}?${params.toString()}`
  );
  return res.route;
}
