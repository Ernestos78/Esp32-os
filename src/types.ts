export type DeskbotMood =
  | 'neutral'
  | 'happy'
  | 'sad'
  | 'think'
  | 'angry'
  | 'sleepy'
  | 'love'
  | 'surprised'
  | 'wink'
  | 'cool'
  | 'dizzy'
  | 'shy'
  | 'excited'
  | 'party'
  | 'cyber';

export interface BundleFile {
  path: string;
  name: string;
  category: string;
  language: string;
  bytes: number;
  lines: number;
  content: string;
}

export interface DeskbotBundle {
  status: string;
  licenta: string;
  rezumat_ro: string;
  pasi_aplicare: string[];
  cum_compilezi_si_flashezi: {
    gitlab_ci: string;
    github_actions: string;
    scriere_pe_placa: string;
    local_esp_idf: string;
  };
  totalFiles: number;
  totalBytes: number;
  files: BundleFile[];
}

export interface DeskbotEvent {
  id: string;
  time: string;
  source: 'local' | 'web' | 'vision' | 'pc' | 'eroare' | 'oled';
  heard?: string;
  text: string;
  mood: DeskbotMood;
}

export interface PinConfigState {
  ssid: string;
  mac: string;
  wake: 0 | 1 | 2;
  sh1106: 0 | 1;
  mirror: 0 | 1;
  sda: number;
  scl: number;
  sck: number;
  ws: number;
  sd: number;
  lowPins: string;
  highPins: string;
  camPins: string;
}

export interface PinIssue {
  severity: 'error' | 'warning';
  field: string;
  pin?: number;
  message: string;
}

export interface PartitionEntry {
  name: string;
  type: string;
  subType: string;
  offsetBytes: number;
  sizeBytes: number;
  offsetHex: string;
  sizeLabel: string;
}

export interface AuditFinding {
  id: string;
  severity: 'pass' | 'warn' | 'info';
  title: string;
  file: string;
  detail: string;
  action?: string;
}
