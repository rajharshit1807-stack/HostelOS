import { useCallback, useEffect, useState, type FormEvent } from "react";
import { findShortestRoute, getCampusGraph } from "../../api/campus";
import { ApiError } from "../../api/client";
import { getMyRoom } from "../../api/rooms";
import { RouteResultCard } from "../../components/campus/RouteResultCard";
import {
  AlertBanner,
  Button,
  LoadingIndicator,
  Select,
} from "../../components/ui";
import { useToast } from "../../context/ToastContext";
import type {
  CampusNodeDto,
  ShortestPathResultDto,
} from "../../types/api";

export function StudentNavigationPage() {
  const { showToast } = useToast();

  const [loading, setLoading] = useState(true);
  const [errorMsg, setErrorMsg] = useState<string | null>(null);
  const [nodes, setNodes] = useState<CampusNodeDto[]>([]);

  const [fromNodeId, setFromNodeId] = useState("");
  const [toNodeId, setToNodeId] = useState("");
  const [defaultRoomName, setDefaultRoomName] = useState<string | null>(null);
  const [computingRoute, setComputingRoute] = useState(false);
  const [routeResult, setRouteResult] = useState<ShortestPathResultDto | null>(null);

  const loadData = useCallback(async () => {
    setLoading(true);
    setErrorMsg(null);
    try {
      const [graph, myRoom] = await Promise.all([
        getCampusGraph(),
        getMyRoom().catch(() => null),
      ]);
      setNodes(graph.nodes);

      if (myRoom?.hasRoom && myRoom.blockNodeId) {
        const linkedNode = graph.nodes.find((n) => n.nodeId === myRoom.blockNodeId);
        if (linkedNode) {
          setFromNodeId((current) => current || linkedNode.nodeId);
          setDefaultRoomName(linkedNode.name);
        }
      }
    } catch (err) {
      setErrorMsg(err instanceof ApiError ? err.message : "Failed to load campus navigation.");
    } finally {
      setLoading(false);
    }
  }, []);

  useEffect(() => {
    void loadData();
  }, [loadData]);

  const handleFindRoute = async (e: FormEvent) => {
    e.preventDefault();
    setRouteResult(null);
    if (!fromNodeId || !toNodeId) {
      showToast("Select both a starting location and a destination.", "error");
      return;
    }
    setComputingRoute(true);
    try {
      const res = await findShortestRoute(fromNodeId, toNodeId);
      setRouteResult(res);
    } catch (err) {
      showToast(err instanceof ApiError ? err.message : "Could not calculate route.", "error");
    } finally {
      setComputingRoute(false);
    }
  };

  const nodeOptions = [
    { value: "", label: "Select a location" },
    ...nodes.map((n) => ({ value: n.nodeId, label: `${n.name} — ${n.type}` })),
  ];

  return (
    <div className="space-y-6">
      <div className="flex flex-wrap items-start justify-between gap-4 border-b border-[var(--border-subtle)] pb-4">
        <div>
          <h2 className="text-xl font-semibold text-[var(--text-heading)]">Campus Navigation</h2>
          <p className="mt-1 text-sm text-[var(--text-secondary)]">
            Find the shortest walking route between hostel blocks and campus locations.
          </p>
        </div>
        <Button variant="secondary" size="sm" onClick={() => void loadData()}>
          Refresh
        </Button>
      </div>

      {errorMsg && (
        <AlertBanner variant="danger" title="Error loading campus map" message={errorMsg} />
      )}

      {loading ? (
        <LoadingIndicator label="Loading campus map..." />
      ) : (
        <div className="space-y-5">
          {nodes.length < 2 ? (
            <AlertBanner
              variant="info"
              title="Navigation not ready yet"
              message="The Warden has not added enough campus locations and walking paths yet."
            />
          ) : (
            <form
              onSubmit={(e) => void handleFindRoute(e)}
              className="space-y-4 rounded-lg border border-[var(--border-subtle)] bg-[var(--bg-surface)] p-5"
            >
              <div className="grid grid-cols-1 gap-4 sm:grid-cols-2">
                <Select
                  label="Starting Location"
                  value={fromNodeId}
                  onChange={(e) => setFromNodeId(e.target.value)}
                  options={nodeOptions}
                />
                <Select
                  label="Destination Location"
                  value={toNodeId}
                  onChange={(e) => setToNodeId(e.target.value)}
                  options={nodeOptions}
                />
              </div>
              <div className="flex flex-wrap items-center justify-between gap-3">
                <p className="text-xs text-[var(--text-secondary)]">
                  {defaultRoomName
                    ? `Defaulted to your hostel block location: ${defaultRoomName}. You can change it above.`
                    : "Choose any starting location and destination."}
                </p>
                <Button type="submit" loading={computingRoute}>
                  Find Shortest Route
                </Button>
              </div>
            </form>
          )}

          {routeResult && <RouteResultCard route={routeResult} />}
        </div>
      )}
    </div>
  );
}
