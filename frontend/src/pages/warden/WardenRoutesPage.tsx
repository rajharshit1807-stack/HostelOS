import { useCallback, useEffect, useMemo, useState, type FormEvent } from "react";
import { Plus } from "lucide-react";
import {
  CAMPUS_NODE_TYPES,
  addCampusEdge,
  addCampusNode,
  findShortestRoute,
  getCampusGraph,
  removeCampusEdge,
  removeCampusNode,
  updateCampusEdge,
  updateCampusNode,
  type CampusNodeType,
} from "../../api/campus";
import { ApiError } from "../../api/client";
import { RouteResultCard } from "../../components/campus/RouteResultCard";
import {
  AlertBanner,
  Button,
  ConfirmationDialog,
  DataTable,
  Input,
  LoadingIndicator,
  Modal,
  Select,
  type TableColumn,
} from "../../components/ui";
import { useToast } from "../../context/ToastContext";
import type {
  CampusEdgeDto,
  CampusNodeDto,
  ShortestPathResultDto,
} from "../../types/api";

type TabKey = "preview" | "nodes" | "edges";

export function WardenRoutesPage() {
  const { showToast } = useToast();

  const [activeTab, setActiveTab] = useState<TabKey>("preview");
  const [loading, setLoading] = useState(true);
  const [errorMsg, setErrorMsg] = useState<string | null>(null);

  const [nodes, setNodes] = useState<CampusNodeDto[]>([]);
  const [edges, setEdges] = useState<CampusEdgeDto[]>([]);

  // Route Preview state
  const [fromNodeId, setFromNodeId] = useState("");
  const [toNodeId, setToNodeId] = useState("");
  const [computingRoute, setComputingRoute] = useState(false);
  const [routeResult, setRouteResult] = useState<ShortestPathResultDto | null>(null);

  // Add / Edit Location modal
  const [nodeModalOpen, setNodeModalOpen] = useState(false);
  const [editingNode, setEditingNode] = useState<CampusNodeDto | null>(null);
  const [nodeName, setNodeName] = useState("");
  const [nodeType, setNodeType] = useState<CampusNodeType>("Hostel");
  const [savingNode, setSavingNode] = useState(false);

  // Delete Location confirmation
  const [deleteNodeTarget, setDeleteNodeTarget] = useState<CampusNodeDto | null>(null);
  const [deletingNode, setDeletingNode] = useState(false);

  // Add / Edit Pathway modal
  const [edgeModalOpen, setEdgeModalOpen] = useState(false);
  const [editingEdge, setEditingEdge] = useState<CampusEdgeDto | null>(null);
  const [edgeFrom, setEdgeFrom] = useState("");
  const [edgeTo, setEdgeTo] = useState("");
  const [edgeDistance, setEdgeDistance] = useState("100");
  const [savingEdge, setSavingEdge] = useState(false);

  // Delete Pathway confirmation
  const [deleteEdgeTarget, setDeleteEdgeTarget] = useState<CampusEdgeDto | null>(null);
  const [deletingEdge, setDeletingEdge] = useState(false);

  const loadGraph = useCallback(async () => {
    setLoading(true);
    setErrorMsg(null);
    try {
      const graph = await getCampusGraph();
      setNodes(graph.nodes);
      setEdges(graph.edges);
    } catch (err) {
      setErrorMsg(err instanceof ApiError ? err.message : "Failed to load campus map.");
    } finally {
      setLoading(false);
    }
  }, []);

  useEffect(() => {
    void loadGraph();
  }, [loadGraph]);

  const nodeMap = useMemo(() => {
    const map = new Map<string, CampusNodeDto>();
    for (const n of nodes) map.set(n.nodeId, n);
    return map;
  }, [nodes]);

  const getLocationName = (id: string): string => {
    return nodeMap.get(id)?.name ?? "Unknown location";
  };

  // --- Route Search ---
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

  // --- Location CRUD ---
  const openAddNode = () => {
    setEditingNode(null);
    setNodeName("");
    setNodeType("Hostel");
    setNodeModalOpen(true);
  };

  const openEditNode = (node: CampusNodeDto) => {
    setEditingNode(node);
    setNodeName(node.name);
    setNodeType(
      CAMPUS_NODE_TYPES.includes(node.type as CampusNodeType)
        ? (node.type as CampusNodeType)
        : "Junction"
    );
    setNodeModalOpen(true);
  };

  const handleSaveNode = async (e: FormEvent) => {
    e.preventDefault();
    if (!nodeName.trim()) {
      showToast("Location name is required.", "error");
      return;
    }
    setSavingNode(true);
    try {
      if (editingNode) {
        await updateCampusNode(editingNode.nodeId, {
          name: nodeName.trim(),
          type: nodeType,
        });
        showToast("Location updated.", "success");
      } else {
        await addCampusNode({
          name: nodeName.trim(),
          type: nodeType,
        });
        showToast("Location added.", "success");
      }
      setNodeModalOpen(false);
      await loadGraph();
    } catch (err) {
      showToast(err instanceof ApiError ? err.message : "Could not save location.", "error");
    } finally {
      setSavingNode(false);
    }
  };

  const handleConfirmDeleteNode = async () => {
    if (!deleteNodeTarget) return;
    setDeletingNode(true);
    try {
      await removeCampusNode(deleteNodeTarget.nodeId);
      showToast(`Removed ${deleteNodeTarget.name}.`, "info");
      setDeleteNodeTarget(null);
      setRouteResult(null);
      await loadGraph();
    } catch (err) {
      showToast(err instanceof ApiError ? err.message : "Could not remove location.", "error");
    } finally {
      setDeletingNode(false);
    }
  };

  // --- Pathway CRUD ---
  const openAddEdge = () => {
    setEditingEdge(null);
    setEdgeFrom(nodes[0]?.nodeId ?? "");
    setEdgeTo(nodes[1]?.nodeId ?? "");
    setEdgeDistance("100");
    setEdgeModalOpen(true);
  };

  const openEditEdge = (edge: CampusEdgeDto) => {
    setEditingEdge(edge);
    setEdgeFrom(edge.fromNodeId);
    setEdgeTo(edge.toNodeId);
    setEdgeDistance(String(edge.distanceMetres));
    setEdgeModalOpen(true);
  };

  const handleSaveEdge = async (e: FormEvent) => {
    e.preventDefault();
    const dist = Number.parseInt(edgeDistance, 10);
    if (!edgeFrom || !edgeTo) {
      showToast("Select both starting and destination locations.", "error");
      return;
    }
    if (edgeFrom === edgeTo) {
      showToast("Choose two different locations.", "error");
      return;
    }
    if (!Number.isInteger(dist) || dist <= 0) {
      showToast("Pathway distance must be a positive number in metres.", "error");
      return;
    }
    setSavingEdge(true);
    try {
      if (editingEdge) {
        await updateCampusEdge({
          fromNodeId: editingEdge.fromNodeId,
          toNodeId: editingEdge.toNodeId,
          distanceMetres: dist,
        });
        showToast("Pathway distance updated.", "success");
      } else {
        await addCampusEdge({
          fromNodeId: edgeFrom,
          toNodeId: edgeTo,
          distanceMetres: dist,
        });
        showToast("Pathway added.", "success");
      }
      setEdgeModalOpen(false);
      setRouteResult(null);
      await loadGraph();
    } catch (err) {
      showToast(err instanceof ApiError ? err.message : "Could not save pathway.", "error");
    } finally {
      setSavingEdge(false);
    }
  };

  const handleConfirmDeleteEdge = async () => {
    if (!deleteEdgeTarget) return;
    setDeletingEdge(true);
    try {
      await removeCampusEdge(deleteEdgeTarget.fromNodeId, deleteEdgeTarget.toNodeId);
      showToast("Pathway removed.", "info");
      setDeleteEdgeTarget(null);
      setRouteResult(null);
      await loadGraph();
    } catch (err) {
      showToast(err instanceof ApiError ? err.message : "Could not remove pathway.", "error");
    } finally {
      setDeletingEdge(false);
    }
  };

  const nodeColumns: TableColumn<CampusNodeDto>[] = [
    {
      key: "name",
      header: "Location Name",
      render: (n) => <span className="font-medium text-[var(--text-heading)]">{n.name}</span>,
    },
    {
      key: "type",
      header: "Type",
      render: (n) => <span className="text-sm text-[var(--text-secondary)]">{n.type}</span>,
    },
    {
      key: "actions",
      header: "Actions",
      className: "text-right",
      render: (n) => (
        <div className="flex justify-end gap-2">
          <Button size="sm" variant="secondary" onClick={() => openEditNode(n)}>
            Edit
          </Button>
          <Button size="sm" variant="danger" onClick={() => setDeleteNodeTarget(n)}>
            Remove
          </Button>
        </div>
      ),
    },
  ];

  const edgeColumns: TableColumn<CampusEdgeDto>[] = [
    {
      key: "from",
      header: "Location A",
      render: (e) => (
        <span className="font-medium text-[var(--text-heading)]">
          {getLocationName(e.fromNodeId)}
        </span>
      ),
    },
    {
      key: "to",
      header: "Location B",
      render: (e) => (
        <span className="font-medium text-[var(--text-heading)]">
          {getLocationName(e.toNodeId)}
        </span>
      ),
    },
    {
      key: "dist",
      header: "Distance",
      render: (e) => <span>{e.distanceMetres} m</span>,
    },
    {
      key: "actions",
      header: "Actions",
      className: "text-right",
      render: (e) => (
        <div className="flex justify-end gap-2">
          <Button size="sm" variant="secondary" onClick={() => openEditEdge(e)}>
            Edit Distance
          </Button>
          <Button size="sm" variant="danger" onClick={() => setDeleteEdgeTarget(e)}>
            Remove
          </Button>
        </div>
      ),
    },
  ];

  const nodeOptions = [
    { value: "", label: "Select a location" },
    ...nodes.map((n) => ({ value: n.nodeId, label: `${n.name} — ${n.type}` })),
  ];

  return (
    <div className="space-y-6">
      <div className="flex flex-wrap items-start justify-between gap-4 border-b border-[var(--border-subtle)] pb-4">
        <div>
          <h2 className="text-xl font-semibold text-[var(--text-heading)]">Campus Routes</h2>
          <p className="mt-1 text-sm text-[var(--text-secondary)]">
            Manage campus locations and walking pathways, and find the shortest route between any two places.
          </p>
        </div>
        <div className="flex flex-wrap items-center gap-2">
          <Button variant="secondary" size="sm" onClick={() => void loadGraph()}>
            Refresh
          </Button>
          <Button variant="secondary" size="sm" onClick={openAddEdge} disabled={nodes.length < 2}>
            <Plus className="h-4 w-4" aria-hidden="true" />
            Add Pathway
          </Button>
          <Button size="sm" onClick={openAddNode}>
            <Plus className="h-4 w-4" aria-hidden="true" />
            Add Location
          </Button>
        </div>
      </div>

      {errorMsg && <AlertBanner variant="danger" title="Error loading campus map" message={errorMsg} />}

      {/* Tabs */}
      <div className="flex flex-wrap gap-2 border-b border-[var(--border-subtle)] pb-2">
        {(
          [
            { key: "preview", label: "Route Finder" },
            { key: "nodes", label: `Campus Locations (${nodes.length})` },
            { key: "edges", label: `Campus Pathways (${edges.length})` },
          ] as { key: TabKey; label: string }[]
        ).map((tab) => (
          <button
            key={tab.key}
            type="button"
            onClick={() => setActiveTab(tab.key)}
            className={`rounded-lg px-3.5 py-1.5 text-sm font-medium cursor-pointer transition-colors ${
              activeTab === tab.key
                ? "bg-[var(--brand-primary)] text-white"
                : "text-[var(--text-secondary)] hover:bg-[var(--bg-hover)] hover:text-[var(--text-primary)]"
            }`}
          >
            {tab.label}
          </button>
        ))}
      </div>

      {loading ? (
        <LoadingIndicator label="Loading campus map..." />
      ) : (
        <>
          {activeTab === "preview" && (
            <div className="space-y-5">
              {nodes.length < 2 ? (
                <AlertBanner
                  variant="info"
                  title="Add at least two locations"
                  message="Create campus locations and connect them with walking pathways to calculate routes."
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
                  <div className="flex justify-end">
                    <Button type="submit" loading={computingRoute}>
                      Find Shortest Route
                    </Button>
                  </div>
                </form>
              )}

              {routeResult && <RouteResultCard route={routeResult} />}
            </div>
          )}

          {activeTab === "nodes" && (
            <div className="space-y-3">
              <p className="text-xs text-[var(--text-secondary)]">
                Removing a location also removes its connected pathways. Hostel blocks can be linked to these locations in Rooms & Transfers.
              </p>
              <DataTable
                columns={nodeColumns}
                data={nodes}
                rowKey={(n) => n.nodeId}
                emptyTitle="No campus locations added"
                emptyDescription="Add locations such as Maintenance Office, Main Gate, Hostel Block A, or Mess Hall."
              />
            </div>
          )}

          {activeTab === "edges" && (
            <DataTable
              columns={edgeColumns}
              data={edges}
              rowKey={(e) => `${e.fromNodeId}|${e.toNodeId}`}
              emptyTitle="No campus pathways added"
              emptyDescription="Connect two locations with a walking distance in metres."
            />
          )}
        </>
      )}

      {/* Add / Edit Location Modal */}
      <Modal
        open={nodeModalOpen}
        title={editingNode ? `Edit Location — ${editingNode.name}` : "Add Campus Location"}
        onClose={() => !savingNode && setNodeModalOpen(false)}
      >
        <form onSubmit={(e) => void handleSaveNode(e)} className="space-y-4">
          <Input
            label="Location Name"
            required
            value={nodeName}
            onChange={(e) => setNodeName(e.target.value)}
            placeholder="e.g., Hostel Block A"
          />
          <Select
            label="Location Type"
            value={nodeType}
            onChange={(e) => setNodeType(e.target.value as CampusNodeType)}
            options={CAMPUS_NODE_TYPES.map((t) => ({ value: t, label: t }))}
          />
          <div className="flex justify-end gap-2">
            <Button
              type="button"
              variant="secondary"
              disabled={savingNode}
              onClick={() => setNodeModalOpen(false)}
            >
              Cancel
            </Button>
            <Button type="submit" loading={savingNode}>
              {editingNode ? "Save Location" : "Add Location"}
            </Button>
          </div>
        </form>
      </Modal>

      {/* Delete Location Confirmation */}
      <ConfirmationDialog
        open={deleteNodeTarget !== null}
        title="Remove Campus Location?"
        message={
          deleteNodeTarget
            ? `Remove ${deleteNodeTarget.name}? Connected pathways will also be removed. Locations linked to a hostel block cannot be deleted until unlinked.`
            : ""
        }
        confirmLabel="Remove"
        danger
        loading={deletingNode}
        onConfirm={() => void handleConfirmDeleteNode()}
        onCancel={() => !deletingNode && setDeleteNodeTarget(null)}
      />

      {/* Add / Edit Pathway Modal */}
      <Modal
        open={edgeModalOpen}
        title={editingEdge ? "Update Pathway Distance" : "Add Campus Pathway"}
        onClose={() => !savingEdge && setEdgeModalOpen(false)}
      >
        <form onSubmit={(e) => void handleSaveEdge(e)} className="space-y-4">
          <Select
            label="Location A"
            value={edgeFrom}
            disabled={editingEdge !== null}
            onChange={(e) => setEdgeFrom(e.target.value)}
            options={nodeOptions}
          />
          <Select
            label="Location B"
            value={edgeTo}
            disabled={editingEdge !== null}
            onChange={(e) => setEdgeTo(e.target.value)}
            options={nodeOptions}
          />
          <Input
            label="Distance (Metres)"
            type="number"
            min={1}
            required
            value={edgeDistance}
            onChange={(e) => setEdgeDistance(e.target.value)}
          />
          <div className="flex justify-end gap-2">
            <Button
              type="button"
              variant="secondary"
              disabled={savingEdge}
              onClick={() => setEdgeModalOpen(false)}
            >
              Cancel
            </Button>
            <Button type="submit" loading={savingEdge}>
              {editingEdge ? "Save Distance" : "Add Pathway"}
            </Button>
          </div>
        </form>
      </Modal>

      {/* Delete Pathway Confirmation */}
      <ConfirmationDialog
        open={deleteEdgeTarget !== null}
        title="Remove Campus Pathway?"
        message={
          deleteEdgeTarget
            ? `Remove pathway between ${getLocationName(deleteEdgeTarget.fromNodeId)} and ${getLocationName(deleteEdgeTarget.toNodeId)} (${deleteEdgeTarget.distanceMetres} m)?`
            : ""
        }
        confirmLabel="Remove"
        danger
        loading={deletingEdge}
        onConfirm={() => void handleConfirmDeleteEdge()}
        onCancel={() => !deletingEdge && setDeleteEdgeTarget(null)}
      />
    </div>
  );
}
